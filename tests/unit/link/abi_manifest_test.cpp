// Unit tests for linker-native in-memory target ABI manifests (#3679).
import std;
import ycxx.link.abi_manifest;
import ycxx.link.elf.hosted;
import ycxx.obj;
import ycxx.obj.elf;
import ycxx.unit;

namespace {

using ycxx::unit::check;
namespace obj = ycxx::obj;
namespace link = ycxx::link;
namespace hosted = ycxx::link::elf::hosted;

std::string make_x86_64_caller_elf(std::string_view callee_name) {
  obj::object o;
  o.name = "caller.o";
  o.arch = obj::target::x86_64_linux;
  const auto text = o.add_section(obj::standard_section::text);
  auto& sec = o.sections[text];
  o.define("_start", obj::binding::global, text);
  const auto callee = o.reference(std::string(callee_name));
  // call callee_name (e8 00 00 00 00); ret (c3)
  sec.emit(std::array<std::uint8_t, 5>{0xe8, 0, 0, 0, 0});
  sec.relocate(obj::reloc_kind::x86_64_plt32, callee, -4);
  sec.emit(std::array<std::uint8_t, 1>{0xc3});
  auto bytes = obj::elf::write_object(o);
  check(bytes.has_value(), "write x86_64 caller ELF");
  return std::string(reinterpret_cast<const char*>(bytes->data()), bytes->size());
}

std::string make_aarch64_caller_elf(std::string_view callee_name) {
  obj::object o;
  o.name = "caller_a64.o";
  o.arch = obj::target::aarch64_linux;
  const auto text = o.add_section(obj::standard_section::text);
  auto& sec = o.sections[text];
  o.define("_start", obj::binding::global, text);
  const auto callee = o.reference(std::string(callee_name));
  // bl callee_name (0x94000000); ret (0xd65f03c0)
  sec.emit32(0x94000000u);
  sec.relocate(obj::reloc_kind::branch26, callee, 0);
  sec.emit32(0xd65f03c0u);
  auto bytes = obj::elf::write_object(o);
  check(bytes.has_value(), "write aarch64 caller ELF");
  return std::string(reinterpret_cast<const char*>(bytes->data()), bytes->size());
}

bool contains_bytes(std::span<const std::uint8_t> hay, std::string_view needle) {
  std::string_view sv(reinterpret_cast<const char*>(hay.data()), hay.size());
  return sv.find(needle) != std::string_view::npos;
}

void manifest_lookup_and_versions() {
  // glibc x86_64 availability checks.
  {
    auto ok = link::glibc_x86_64_manifest.lookup("puts", {2, 17, 0});
    check(ok.has_value() && (*ok)->soname == "libc.so.6" && (*ok)->version_name == "GLIBC_2.2.5",
          "x86_64 puts available at glibc 2.17");

    auto too_old = link::glibc_x86_64_manifest.lookup("getrandom", {2, 17, 0});
    check(!too_old.has_value() && too_old.error().status == link::abi_lookup_status::requires_newer_version &&
              too_old.error().symbol && too_old.error().symbol->introduced == link::abi_version{2, 25, 0},
          "x86_64 getrandom requires glibc 2.25");

    auto ok228 = link::glibc_x86_64_manifest.lookup("getrandom", {2, 28, 0});
    check(ok228.has_value() && (*ok228)->version_name == "GLIBC_2.25", "x86_64 getrandom available at glibc 2.28");

    auto missing = link::glibc_x86_64_manifest.lookup("no_such_symbol_xyz", {2, 34, 0});
    check(!missing.has_value() && missing.error().status == link::abi_lookup_status::not_found,
          "unknown symbol returns not_found");
  }

  // glibc aarch64 baseline version (GLIBC_2.17).
  {
    auto ok = link::glibc_aarch64_manifest.lookup("puts", {2, 17, 0});
    check(ok.has_value() && (*ok)->soname == "libc.so.6" && (*ok)->version_name == "GLIBC_2.17",
          "aarch64 puts uses GLIBC_2.17");

    auto tid_old = link::glibc_aarch64_manifest.lookup("gettid", {2, 28, 0});
    check(!tid_old.has_value() && tid_old.error().status == link::abi_lookup_status::requires_newer_version,
          "aarch64 gettid requires glibc 2.30");
  }

  // Darwin arm64 libSystem manifest.
  {
    auto ok = link::darwin_arm64_manifest.lookup("_abs", {13, 0, 0});
    check(ok.has_value() && (*ok)->soname == "/usr/lib/libSystem.B.dylib", "darwin _abs in libSystem.B.dylib");
  }
}

void zero_sysroot_elf_manifest_link() {
  // 1. x86_64 dynamic link against in-memory glibc manifest with zero on-disk .so files.
  {
    const std::string obj_bytes = make_x86_64_caller_elf("puts");
    hosted::input in{hosted::input_kind::object, obj::archive::input{"caller.o", obj_bytes}, false};
    hosted::options opts;
    opts.manifest = link::abi_manifest_kind::glibc_x86_64;
    opts.target_version = {2, 28, 0};
    auto image = hosted::link(std::span(&in, 1), opts);
    check(image.has_value(), "x86_64 zero-sysroot manifest link succeeds");
    if (image) {
      check(contains_bytes(*image, "/lib64/ld-linux-x86-64.so.2"), "x86_64 PT_INTERP from manifest");
      check(contains_bytes(*image, "libc.so.6"), "x86_64 DT_NEEDED libc.so.6");
      check(contains_bytes(*image, "GLIBC_2.2.5"), "x86_64 verneed GLIBC_2.2.5");
      check(!contains_bytes(*image, "libm.so.6"), "unused libm.so.6 omitted (as-needed)");
    }
  }

  // 2. Version-gated symbol (`getrandom` -> glibc 2.25): fails at 2.17 with exact diagnostic, succeeds at 2.28.
  {
    const std::string obj_bytes = make_x86_64_caller_elf("getrandom");
    hosted::input in{hosted::input_kind::object, obj::archive::input{"caller.o", obj_bytes}, false};

    hosted::options old_opts;
    old_opts.manifest = link::abi_manifest_kind::glibc_x86_64;
    old_opts.target_version = {2, 17, 0};
    auto fail = hosted::link(std::span(&in, 1), old_opts);
    check(!fail.has_value() && fail.error().contains("getrandom") && fail.error().contains("2.25") &&
              fail.error().contains("2.17"),
          "x86_64 getrandom rejected against glibc 2.17 with version diagnostic");

    hosted::options ok_opts;
    ok_opts.manifest = link::abi_manifest_kind::glibc_x86_64;
    ok_opts.target_version = {2, 28, 0};
    auto ok = hosted::link(std::span(&in, 1), ok_opts);
    check(ok.has_value() && contains_bytes(*ok, "GLIBC_2.25"), "x86_64 getrandom links at glibc 2.28 with GLIBC_2.25");
  }

  // 3. AArch64 dynamic link against in-memory glibc manifest with zero on-disk .so files.
  {
    const std::string obj_bytes = make_aarch64_caller_elf("puts");
    hosted::input in{hosted::input_kind::object, obj::archive::input{"caller_a64.o", obj_bytes}, false};
    hosted::options opts;
    opts.manifest = link::abi_manifest_kind::glibc_aarch64;
    opts.target_version = {2, 31, 0};
    auto image = hosted::link(std::span(&in, 1), opts);
    check(image.has_value(), "aarch64 zero-sysroot manifest link succeeds");
    if (image) {
      check(contains_bytes(*image, "/lib/ld-linux-aarch64.so.1"), "aarch64 PT_INTERP from manifest");
      check(contains_bytes(*image, "libc.so.6"), "aarch64 DT_NEEDED libc.so.6");
      check(contains_bytes(*image, "GLIBC_2.17"), "aarch64 verneed GLIBC_2.17");
      check(!contains_bytes(*image, "libm.so.6"), "aarch64 unused libm.so.6 omitted (as-needed)");
    }
  }
}

}  // namespace

int main() {
  manifest_lookup_and_versions();
  zero_sysroot_elf_manifest_link();
  return ycxx::unit::result("unit.abi_manifest");
}
