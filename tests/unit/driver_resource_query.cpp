#include <stdlib.h>

import std;
import ycxx.compile;
import ycxx.engine;
import ycxx.pipeline;
import ycxx.pp;
import ycxx.unit;

extern "C" void ycxx_pp_register_sdk_paths(const char* resource_dir, const char* target_include_dir) noexcept;

int main() {
  namespace fs = std::filesystem;
  using ycxx::unit::check;

  auto path = (fs::temp_directory_path() / "ycxx-resource-query-XXXXXX").native();
  if (!::mkdtemp(path.data())) return 1;
  struct TemporaryDirectory {
    fs::path path;
    ~TemporaryDirectory() {
      std::error_code ignored;
      fs::remove_all(path, ignored);
    }
  } directory{path};
  const auto resources = directory.path / "resources";
  const auto linux_headers = resources / "linux/include";
  const auto common_headers = resources / "common/include";
  const auto include_path = linux_headers.generic_string<char>();
  fs::create_directories(linux_headers);
  fs::create_directories(common_headers);
  std::ofstream(linux_headers / "stddef.h").put('\n');
  std::ofstream(common_headers / "stdarg.h").put('\n');
  ycxx_pp_register_sdk_paths(resources.c_str(), "");

  const std::array<std::string, 2> argv{"--target=x86_64-linux-gnu", "-print-file-name=include"};
  const auto installed = ycxx::compile::driver_query(argv, false, false);
  check(installed && !installed->problem && installed->done.exit_status == 0 && installed->done.err.empty() &&
            installed->done.out == include_path + '\n',
        "resource query uses the registered SDK and writes its include directory");
  fs::remove_all(linux_headers);
  const auto missing = ycxx::compile::driver_query(argv, true, false);
  check(missing && missing->problem && missing->problem->code == "driver.resource_headers" &&
            missing->done.exit_status == 1 && missing->done.out.empty() &&
            missing->done.err.contains(include_path) &&
            missing->done.err.contains(std::make_error_code(std::errc::no_such_file_or_directory).message()) &&
            missing->done.err.contains("\x1b[1;31merror") && missing->done.err.contains("\x1b[1;36mnote") &&
            missing->done.err.contains("\x1b[1;32mhelp"),
        "missing registered resource directory explains the filesystem cause and colors the report");

  std::ofstream(linux_headers).put('\n');
  const auto file = ycxx::compile::driver_query(argv, true, true);
  check(file && file->problem && file->done.exit_status == 1 && file->done.out.empty() &&
            file->done.err.contains("expected a directory at this path") &&
            file->done.err.contains("configured for target 'x86_64-pc-linux-gnu'") &&
            file->done.err.contains("repair the YCXX installation") && !file->done.err.contains('\x1b'),
        "a file at the resource directory path gives the cause, target and repair in unstyled output");

  struct Trace : ycxx::engine::Tracer {
    unsigned count = 0;
    ycxx::engine::TraceEvent last;
    void event(ycxx::engine::TraceEvent report) noexcept override {
      ++count;
      last = std::move(report);
    }
  } trace;
  ycxx::engine::Pool pool(1);
  ycxx::pipeline::Session session(pool);
  ycxx::pp::DiskHost host;
  bool stopped = false;
  const ycxx::compile::Request request{{"-dumpmachine", "-fcheck-policy"}, directory.path.native(), {}, 0};
  const auto rejected = ycxx::compile::run(request, host, session, {}, stopped, {}, &trace);
  check(rejected.exit_status == 1 && !stopped && trace.count == 1 && trace.last.kind == "DriverQuery" &&
            trace.last.key == "ycxx cxx query" && trace.last.outcome == ycxx::engine::Outcome::failed &&
            trace.last.span.file.empty() && trace.last.errors == rejected.err &&
            rejected.err.contains("use '-fcheck-policies'"),
        "a traced compiler request attributes the rejected query and repair to the early query event");
  return ycxx::unit::result("unit.driver_resource_query");
}
