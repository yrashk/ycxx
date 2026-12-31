import std;
import ycxx.ast.target;
import ycxx.ast.types;
import ycxx.pp;
import ycxx.unit;

namespace {

using namespace ycxx;
using ast::Compatibility;
using unit::check;

bool defines(std::string_view text, std::string_view name, std::string_view value) {
  return text.contains(std::format("#define {} {}\n", name, value));
}

bool has_macro_prefix(std::string_view text, std::string_view name) {
  return text.contains(std::format("#define {}", name));
}

void language_and_target_macros(const ast::Target& target, Compatibility compatibility) {
  const bool darwin = target.operating_system == ast::OperatingSystem::darwin;
  const bool linux_target = target.operating_system == ast::OperatingSystem::linux_;
  const bool wasm = target.object_format == ast::ObjectFormat::wasm;
  const bool c_darwin_aliases = darwin && compatibility == Compatibility::clang;
  const auto pointer_size = std::format("{}", target.pointer_size);

  for (bool freestanding : {false, true}) {
    const auto c = pp::c23_predefined_text(target, freestanding, 2, compatibility);
    const auto cxx = pp::predefined_text(target, freestanding, 2, compatibility, /*exceptions=*/true, /*rtti=*/true);
    // N3220 §6.10.10.2, including the three results of __has_embed.
    for (std::string_view definition : {"__STDC__ 1", "__STDC_VERSION__ 202311L", "__STDC_UTF_16__ 1",
                                         "__STDC_UTF_32__ 1", "__STDC_EMBED_NOT_FOUND__ 0", "__STDC_EMBED_FOUND__ 1",
                                         "__STDC_EMBED_EMPTY__ 2"})
      check(c.contains(std::format("#define {}\n", definition)), definition);
    check(defines(c, "__STDC_HOSTED__", freestanding ? "0" : "1") &&
              defines(cxx, "__STDC_HOSTED__", freestanding ? "0" : "1"),
          "hostedness is chosen independently of the language");
    // #4708. N3096 §§6.10 and 7.1.3. This reserved implementation macro
    // selects the ISO C path in headers for every C23 compatibility profile.
    check(defines(c, "__STRICT_ANSI__", "1"), "hosted and freestanding C23 define the ISO dialect marker");
    check(!has_macro_prefix(cxx, "__STRICT_ANSI__"), "the C23 marker leaves C++ header selection unchanged");
    for (std::string_view name : {"ATOMICS", "COMPLEX", "THREADS", "VLA"})
      check(defines(c, std::format("__STDC_NO_{}__", name), "1"), name);
    for (std::string_view name : {"__cplusplus ", "__cpp_", "__STDCPP_", "__GXX_RTTI ", "_GNU_SOURCE ",
                                  "__STDC_IEC_", "__BITINT_MAXWIDTH__ ", "__SIZEOF_INT128__ ", "__FLOAT128__ ",
                                  "__FLT16_MAX__ ", "__FLT32_MAX__ ", "__FLT64_MAX__ ", "__GCC_ATOMIC_",
                                  "__GCC_HAVE_SYNC_COMPARE_AND_SWAP_"})
      check(!has_macro_prefix(c, name), name);

    for (std::string_view definition : {"__ycxx__ 1", "__GNUC__ 4", "__CHAR_BIT__ 8", "__INT_WIDTH__ 32",
                                         "__FLT_RADIX__ 2", "__ORDER_LITTLE_ENDIAN__ 1234", "__PIC__ 2", "__pic__ 2"}) {
      const auto directive = std::format("#define {}\n", definition);
      check(c.contains(directive) && cxx.contains(directive), definition);
    }
    check(defines(c, "__SIZEOF_POINTER__", pointer_size) && defines(cxx, "__SIZEOF_POINTER__", pointer_size) &&
              has_macro_prefix(c, "__BYTE_ORDER__ ") && has_macro_prefix(cxx, "__BYTE_ORDER__ "),
          "both languages expose the selected target's pointer width and byte order");
    if (target.supports(ast::NativeOperation::gnu_atomic32)) {
      check(defines(c, "__ATOMIC_RELAXED", "0") && defines(c, "__ATOMIC_SEQ_CST", "5"),
            "C retains the GNU atomic order constants");
      check(defines(cxx, "__GCC_ATOMIC_INT_LOCK_FREE", "2") && defines(cxx, "__GCC_ATOMIC_POINTER_LOCK_FREE", "2"),
            "C++ retains the GNU lock-free atomic predefines");
    }

    check(has_macro_prefix(c, "TARGET_OS_") == c_darwin_aliases &&
              defines(c, "TARGET_OS_MAC", "1") == c_darwin_aliases &&
              defines(c, "TARGET_OS_OSX", "1") == c_darwin_aliases &&
              defines(c, "TARGET_OS_IPHONE", "0") == c_darwin_aliases,
          "unreserved Darwin aliases follow C Clang compatibility");
    check(defines(cxx, "TARGET_OS_MAC", "1") == darwin &&
              defines(c, "__APPLE__", "1") == darwin && defines(c, "__MACH__", "1") == darwin,
          "Darwin's existing C++ aliases and reserved C macros stay target-specific");
    check(defines(c, "__linux__", "1") == linux_target && defines(c, "__gnu_linux__", "1") == linux_target &&
              !has_macro_prefix(c, "linux ") && !has_macro_prefix(c, "unix "),
          "C Linux defines its reserved names and leaves ordinary aliases available");
    check(defines(c, "__wasm__", "1") == wasm && defines(c, "__wasi__", "1") == wasm &&
              defines(c, "__wasip1__", "1") == wasm,
          "C retains the WASI target identifiers");
    if (wasm) {
      check(defines(c, "__wasm32__", "1") == (target.pointer_size == 4) &&
                defines(c, "__wasm64__", "1") == (target.pointer_size == 8),
            "C distinguishes the two WASI widths");
      check(defines(cxx, "__BITINT_MAXWIDTH__", "128") && defines(cxx, "__FLOAT128__", "1") &&
                defines(cxx, "__GCC_HAVE_SYNC_COMPARE_AND_SWAP_4", "1"),
            "C++ retains its WASI numeric and atomic extensions");
    }

    check(has_macro_prefix(cxx, "__cplusplus ") && defines(cxx, "__cpp_raw_strings", "200710L") &&
              has_macro_prefix(cxx, "__STDCPP_DEFAULT_NEW_ALIGNMENT__ ") && !has_macro_prefix(cxx, "__STDC_VERSION__ "),
          "C++ retains its own feature macros");
    check(defines(cxx, "_GNU_SOURCE", "1") == (linux_target || wasm), "C++ retains its GNU header policy");
    if (target.has(ast::Builtin::int128))
      check(defines(cxx, "__SIZEOF_INT128__", "16"), "C++ retains its existing extended integer capability");
    const bool float_aliases = compatibility != Compatibility::clang;
    check(has_macro_prefix(cxx, "__FLT32_MAX__ ") == float_aliases &&
              has_macro_prefix(cxx, "__FLT64_MAX__ ") == float_aliases,
          "C++ Float32 and Float64 predefines follow the selected compatibility profile");
    check(has_macro_prefix(cxx, "__FLT16_MAX__ ") == target.has(ast::Builtin::float16),
          "C++ reports Float16 on targets that support it");
    check(defines(cxx, "__cpp_rtti", "199711L") && defines(cxx, "__GXX_RTTI", "1"), "C++ reports enabled RTTI");
    const auto no_rtti = pp::predefined_text(target, freestanding, 2, compatibility, /*exceptions=*/true, /*rtti=*/false);
    check(!has_macro_prefix(no_rtti, "__cpp_rtti ") && !has_macro_prefix(no_rtti, "__GXX_RTTI "), "C++ omits disabled RTTI");
  }
}

void target_environments(Compatibility compatibility) {
  using ast::TargetEnvironment;
  const auto native = pp::c23_predefined_text(ast::x86_64_linux, false, 2, compatibility, TargetEnvironment::ycxx);
  check(defines(native, "__ycxx_linux__", "1") && defines(native, "__linux__", "1") && !has_macro_prefix(native, "__gnu_linux__ "),
        "C retains the Linux environment override");
  const auto gnu = pp::c23_predefined_text(ast::x86_64_linux, false, 2, compatibility, TargetEnvironment::gnu, {2, 28, 0});
  check(defines(gnu, "__gnu_linux__", "1") && defines(gnu, "__YCXX_TARGET_GLIBC_MAJOR__", "2") &&
            defines(gnu, "__YCXX_TARGET_GLIBC_MINOR__", "28"),
        "C forwards the selected glibc version");
  const auto darwin = pp::c23_predefined_text(ast::aarch64_darwin, false, 2, compatibility,
                                            TargetEnvironment::darwin, {14, 2, 0});
  check(defines(darwin, "__ENVIRONMENT_MAC_OS_X_VERSION_MIN_REQUIRED__", "140200") &&
            defines(darwin, "__ENVIRONMENT_OS_VERSION_MIN_REQUIRED__", "140200"),
        "C forwards the selected macOS deployment version");
}

}  // namespace

int main() {
  for (const auto compatibility : {Compatibility::spec, Compatibility::gcc, Compatibility::clang}) {
    for (const auto* target : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin,
                               &ast::wasm32_wasip1, &ast::wasm64_wasip1})
      language_and_target_macros(*target, compatibility);
    target_environments(compatibility);
  }
  return ycxx::unit::result("unit.pp_predefined");
}
