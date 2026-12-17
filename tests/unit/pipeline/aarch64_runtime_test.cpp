import std;
import ycxx.pipeline;
import ycxx.unit;

namespace fs = std::filesystem;
using ycxx::pipeline::aarch64_linux_runtime;
using ycxx::unit::check;

int main() {
  const auto root = fs::temp_directory_path() / std::format("ycxx-aarch64-runtime-{}", std::random_device{}());
  if (!fs::create_directory(root)) {
    check(false, "create a private staging directory");
    return ycxx::unit::result("unit.pipeline_aarch64_runtime");
  }
  const auto executable = (root / "bin/ycxx").native_encoded_string();
  const auto target_runtime = root / "lib/ycxx/aarch64-unknown-linux-gnu";
  const auto sysroot = (root / "sysroot").native_encoded_string();
  const auto glibc = root / "sysroot/usr/lib/aarch64-linux-gnu";
  fs::create_directories(target_runtime);
  fs::create_directories(glibc);
  for (const auto* name : {"crt1.o", "crti.o", "crtn.o", "libm.so", "libc.so"})
    check(bool(std::ofstream{glibc / name}), name);
  for (const auto* name : {"libgcc_eh.a", "libgcc.a"})
    check(bool(std::ofstream{target_runtime / name}), name);
  std::ofstream{target_runtime / "link-options"} << "-Wl,-u,required_name\n-Wl,--export-dynamic-symbol=exported_name\n";

  const auto without_cxx = aarch64_linux_runtime(executable, sysroot, false);
  check(without_cxx && without_cxx->startup.size() == 2 && without_cxx->system.size() == 4 &&
            without_cxx->finish.size() == 1 && without_cxx->cxx.empty() && without_cxx->undefined.empty() &&
            without_cxx->export_dynamic.empty(),
        "discover only C and compiler runtime inputs when requested");
  const auto missing_cxx = aarch64_linux_runtime(executable, sysroot);
  check(!missing_cxx && missing_cxx.error().contains("libycxx.a"), "diagnose a missing selected C++ runtime");

  for (const auto* name : {"libycxx.a", "libycxx-abi.a"})
    check(bool(std::ofstream{target_runtime / name}), name);
  const auto with_cxx = aarch64_linux_runtime(executable, sysroot);
  check(with_cxx && with_cxx->cxx == std::vector{(target_runtime / "libycxx.a").native_encoded_string(),
                                                (target_runtime / "libycxx-abi.a").native_encoded_string()} &&
            with_cxx->undefined == std::vector<std::string>{"required_name"} &&
            with_cxx->export_dynamic == std::vector<std::string>{"exported_name"},
        "discover the selected C++ archives and link options in order");
  fs::remove(target_runtime / "libgcc.a");
  const auto missing_compiler = aarch64_linux_runtime(executable, sysroot, false);
  check(!missing_compiler && missing_compiler.error().contains("libgcc.a"),
        "diagnose a missing required compiler archive with C++ disabled");
  fs::remove_all(root);
  return ycxx::unit::result("unit.pipeline_aarch64_runtime");
}
