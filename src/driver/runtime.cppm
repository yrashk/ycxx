// `ycxx runtime`: inspect, prewarm, and clean per-target cached libycxx runtimes (#3677).
export module ycxx.driver.runtime;

import std;
import ycxx.ast.target;
import ycxx.pipeline;
import ycxx.pp;
import ycxx.version;

namespace ycxx::driver {
namespace {

namespace fs = std::filesystem;

void runtime_usage(std::ostream& out) {
  std::println(out,
               "usage:\n"
               "  ycxx runtime path [--target=TRIPLE] [--cache-dir=DIR]\n"
               "  ycxx runtime status [--target=TRIPLE] [--cache-dir=DIR]\n"
               "  ycxx runtime prewarm --target=TRIPLE [--target=TRIPLE...] [--from=DIR] [--cache-dir=DIR]\n"
               "  ycxx runtime clean [--target=TRIPLE] [--cache-dir=DIR]\n"
               "\n"
               "Environment:\n"
               "  YCXX_RUNTIME_CACHE_DIR  Override the default per-target runtime cache root\n"
               "                          (default: $XDG_CACHE_HOME/ycxx/runtimes or $HOME/.cache/ycxx/runtimes).");
}

struct RuntimeStatus {
  std::string triple;
  std::string source;  // "installed", "cached", or "missing"
  fs::path dir;
  bool has_libycxx = false;
  bool has_libycxx_abi = false;
  bool has_wasi_crt = false;
};

RuntimeStatus inspect_target(std::string_view executable, std::string_view triple, std::string_view cache_override) {
  std::error_code ec;
  RuntimeStatus st;
  st.triple = std::string(triple);
  const auto check_dir = [&](const fs::path& d, std::string_view label) -> bool {
    if (d.empty() || !fs::is_directory(d, ec)) return false;
    const bool a = fs::is_regular_file(d / "libycxx.a", ec);
    const bool b = fs::is_regular_file(d / "libycxx-abi.a", ec);
    const bool c = fs::is_regular_file(d / "libycxx-wasi-crt.a", ec);
    if (!a && !b && !c) return false;
    st.source = std::string(label);
    st.dir = d;
    st.has_libycxx = a;
    st.has_libycxx_abi = b;
    st.has_wasi_crt = c;
    return true;
  };
  if (check_dir(pipeline::installed_runtime_dir(executable, triple), "installed")) return st;
  if (check_dir(pipeline::cached_runtime_dir(triple, cache_override), "cached")) return st;
  st.source = "missing";
  st.dir = pipeline::cached_runtime_dir(triple, cache_override);
  return st;
}

int stage_runtime_dir(const fs::path& src_dir, const fs::path& dst_dir, std::string_view triple) {
  std::error_code ec;
  if (!fs::is_directory(src_dir, ec)) {
    std::println(std::cerr, "ycxx runtime: source directory '{}' does not exist", src_dir.native());
    return 1;
  }
  const fs::path parent = dst_dir.parent_path();
  if (!parent.empty()) fs::create_directories(parent, ec);
  if (ec) {
    std::println(std::cerr, "ycxx runtime: cannot create '{}': {}", parent.native(), ec.message());
    return 1;
  }
  const fs::path staging = parent / (std::string(triple) + ".staging.tmp");
  fs::remove_all(staging, ec);
  ec.clear();
  fs::create_directories(staging, ec);
  if (ec) {
    std::println(std::cerr, "ycxx runtime: cannot create staging dir '{}': {}", staging.native(), ec.message());
    return 1;
  }
  std::size_t copied = 0;
  for (std::string_view name : {"libycxx.a", "libycxx-abi.a", "libycxx-wasi-crt.a", "link-options",
                                "ycxx-link-options"}) {
    const fs::path from = src_dir / name;
    if (!fs::is_regular_file(from, ec)) continue;
    fs::copy_file(from, staging / name, fs::copy_options::overwrite_existing, ec);
    if (ec) {
      std::println(std::cerr, "ycxx runtime: failed to copy '{}': {}", from.native(), ec.message());
      fs::remove_all(staging, ec);
      return 1;
    }
    ++copied;
  }
  if (copied == 0) {
    fs::remove_all(staging, ec);
    std::println(std::cerr, "ycxx runtime: no runtime archives found in '{}' for '{}'", src_dir.native(), triple);
    return 1;
  }
  {
    std::ofstream stamp(staging / "ycxx-runtime-stamp");
    stamp << "triple=" << triple << "\nversion=" << version << "\n";
    if (!revision.empty()) stamp << "revision=" << revision << "\n";
  }
  fs::remove_all(dst_dir, ec);
  ec.clear();
  fs::rename(staging, dst_dir, ec);
  if (ec) {
    std::println(std::cerr, "ycxx runtime: failed to commit '{}': {}", dst_dir.native(), ec.message());
    fs::remove_all(staging, ec);
    return 1;
  }
  std::println("prewarmed {} -> {} ({} file(s))", triple, dst_dir.native(), copied);
  return 0;
}

}  // namespace

export int run_runtime(std::span<const std::string_view> args) {
  if (args.empty() || args[0] == "--help" || args[0] == "-h") {
    runtime_usage(args.empty() ? std::cerr : std::cout);
    return args.empty() ? 2 : 0;
  }
  const std::string_view cmd = args[0];
  std::vector<std::string> targets;
  std::string cache_dir;
  std::string from_dir;

  for (std::size_t i = 1; i < args.size(); ++i) {
    const std::string_view a = args[i];
    if (a == "--help" || a == "-h") {
      runtime_usage(std::cout);
      return 0;
    }
    if (a == "--target" || a.starts_with("--target=")) {
      if (a == "--target" && i + 1 == args.size()) {
        std::println(std::cerr, "ycxx runtime: missing argument to '--target'");
        return 1;
      }
      const std::string_view raw = a == "--target" ? args[++i] : a.substr(9);
      const ast::Target* t = ast::target_for_triple(raw);
      if (!t) {
        std::println(std::cerr, "ycxx runtime: unsupported target '{}' (use {})", raw, ast::format_supported_targets());
        return 1;
      }
      targets.emplace_back(t->triple);
    } else if (a == "--cache-dir" || a.starts_with("--cache-dir=")) {
      if (a == "--cache-dir" && i + 1 == args.size()) {
        std::println(std::cerr, "ycxx runtime: missing argument to '--cache-dir'");
        return 1;
      }
      cache_dir = std::string(a == "--cache-dir" ? args[++i] : a.substr(12));
    } else if (a == "--from" || a.starts_with("--from=")) {
      if (a == "--from" && i + 1 == args.size()) {
        std::println(std::cerr, "ycxx runtime: missing argument to '--from'");
        return 1;
      }
      from_dir = std::string(a == "--from" ? args[++i] : a.substr(7));
    } else {
      std::println(std::cerr, "ycxx runtime: unknown option '{}'", a);
      return 1;
    }
  }

  const std::string exe = pp::detail::executable_path().value_or("");

  if (cmd == "path") {
    if (targets.empty()) {
      const fs::path root = pipeline::runtime_cache_root(cache_dir);
      if (root.empty()) {
        std::println(std::cerr, "ycxx runtime: cannot determine cache directory (set YCXX_RUNTIME_CACHE_DIR or HOME)");
        return 1;
      }
      std::println("{}", root.native());
      return 0;
    }
    for (const std::string& t : targets) {
      std::println("{}", pipeline::cached_runtime_dir(t, cache_dir).native());
    }
    return 0;
  }

  if (cmd == "status") {
    if (targets.empty()) {
      for (const ast::Target* t : ast::supported_targets) targets.emplace_back(t->triple);
    }
    for (const std::string& t : targets) {
      const RuntimeStatus st = inspect_target(exe, t, cache_dir);
      std::println("{}  {}  libycxx={}  libycxx-abi={}  wasi-crt={}  ({})", st.triple, st.source,
                   st.has_libycxx ? "yes" : "no", st.has_libycxx_abi ? "yes" : "no",
                   st.has_wasi_crt ? "yes" : "no", st.dir.native());
    }
    return 0;
  }

  if (cmd == "prewarm") {
    if (targets.empty()) {
      std::println(std::cerr, "ycxx runtime prewarm: specify at least one '--target=TRIPLE'");
      return 1;
    }
    for (const std::string& t : targets) {
      const fs::path dst = pipeline::cached_runtime_dir(t, cache_dir);
      if (dst.empty()) {
        std::println(std::cerr, "ycxx runtime prewarm: cannot determine cache directory");
        return 1;
      }
      fs::path src;
      if (!from_dir.empty()) {
        src = fs::path(from_dir);
      } else {
        const fs::path installed = pipeline::installed_runtime_dir(exe, t);
        std::error_code ec;
        if (!installed.empty() && fs::is_directory(installed, ec)) src = installed;
      }
      if (src.empty()) {
        std::println(std::cerr,
                     "ycxx runtime prewarm: no prebuilt runtime found for '{}'; pass '--from=DIR' with target "
                     "archives (libycxx.a, libycxx-abi.a)",
                     t);
        return 1;
      }
      if (int rc = stage_runtime_dir(src, dst, t); rc != 0) return rc;
    }
    return 0;
  }

  if (cmd == "clean") {
    std::error_code ec;
    if (targets.empty()) {
      const fs::path root = pipeline::runtime_cache_root(cache_dir);
      if (!root.empty() && fs::exists(root, ec)) {
        fs::remove_all(root, ec);
        if (ec) {
          std::println(std::cerr, "ycxx runtime clean: failed to remove '{}': {}", root.native(), ec.message());
          return 1;
        }
      }
      return 0;
    }
    for (const std::string& t : targets) {
      const fs::path dir = pipeline::cached_runtime_dir(t, cache_dir);
      if (!dir.empty() && fs::exists(dir, ec)) {
        fs::remove_all(dir, ec);
        if (ec) {
          std::println(std::cerr, "ycxx runtime clean: failed to remove '{}': {}", dir.native(), ec.message());
          return 1;
        }
      }
    }
    return 0;
  }

  std::println(std::cerr, "ycxx runtime: unknown subcommand '{}'", cmd);
  runtime_usage(std::cerr);
  return 2;
}

}  // namespace ycxx::driver
