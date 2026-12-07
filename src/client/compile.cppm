// The c++-compatible request (daemon design §3.2, §7.1): a command line in; stdout, stderr, the
// exit status and the output files out. The daemon and the in-process path run this same handler,
// so `ycxx cxx` behaves the same with or without a daemon. Files are read through a `pp::Host`
// (the daemon's file table, or the disk); the client writes the outputs (`write_outputs`).
module;
#include <stdio.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>
export module ycxx.compile;

import std;
import ycxx.obj.macho;
import ycxx.obj.elf;
import ycxx.obj.wasm;
import ycxx.pipeline;
import ycxx.engine;
import ycxx.pp;
import ycxx.ast.target;
import ycxx.hash;

export namespace ycxx::compile {

// The environment variables the driver reads, in one table both paths read (§3.2). All of them
// are configuration variables today; none only renders.
inline constexpr std::array<std::string_view, 7> environment = {"SDKROOT", "DEVELOPER_DIR", "CPATH", "CPLUS_INCLUDE_PATH",
                                                                  "SOURCE_DATE_EPOCH",
    "YCXX_ENGINE_SNAPSHOT_DIR", "YCXX_ENGINE_PAGING_DIR"};

// One request. `argv` follows the front's name, with response files expanded by the client;
// relative paths in it are relative to `cwd`.
// Whether a request's engine events go back to its client (#245): none, events, or events with
// the values of the kinds that can show theirs.
// What a request's trace is for (#245): none, the stream (events), the browser (values too), or a
// browser that shows the build while it runs (`live`, values too; #939).
enum class Trace : std::uint8_t { off, events, values, live };

struct Request {
  std::vector<std::string> argv;
  std::string cwd;
  std::vector<std::pair<std::string, std::string>> env;  // the set variables of `environment`
  std::int64_t build_time = 0;                           // the client's clock, seconds since the epoch
  Trace trace = Trace::off;
  bool color_diagnostics = false;  // the invoking client's stderr
};

struct DependencyFile {
  std::string path;
  std::string rule;
};

// A file the client writes, at a path relative to its working directory.
struct Output {
  std::string path;
  std::vector<std::uint8_t> bytes;
  bool executable = false;
  std::optional<DependencyFile> dependency_file = std::nullopt;  // written after this object
};

// What a request cost and where it was answered (§8.1). The in-process path answers at revision 0.
struct Report {
  std::uint64_t revision = 0;        // the file table's revision the answer reflects
  std::uint32_t restarts = 0;        // times the request was stopped by a batch and run again
  std::uint64_t inputs_changed = 0;  // file-table entries changed by the batches it ran through
  std::uint64_t regions_computed = 0;  // pp regions computed and reused (#85's session counters)
  std::uint64_t regions_reused = 0;
  std::uint64_t executed = 0;   // engine cells executed and validated in this request's session
  std::uint64_t validated = 0;
  std::uint64_t started_at = 0;  // the revision it started from: a later batch may not be in it (`--watch`)
};

struct Done {
  std::int32_t exit_status = 0;
  std::string out;  // stdout
  std::string err;  // stderr
  std::vector<Output> outputs;
  Report report;
};

// Answers a driver query without a project or a build session, if argv asks for one.
std::optional<Done> driver_query(std::span<const std::string> argv);

// Polled while the request runs (every 50 ms or so, on the calling thread); true cancels it, and
// its answer is then meaningless. The daemon also applies batches from it, which restart the
// request where it stopped (daemon design §4.1).
using Stop = std::function<bool()>;

// The variables of `environment` this process has.
std::vector<std::pair<std::string, std::string>> environment_now();
bool diagnostic_terminal();

// The worker pool a session runs on (daemon design §8.2), the same in-process and in the daemon:
// `YCXX_THREADS` workers (default: the hardware's concurrency) and the chaos seed
// `YCXX_CHAOS_SEED`, which perturbs the schedule for tests. Outputs do not depend on either
// (DECISIONS §4).
struct Threads {
  unsigned count = 1;
  std::optional<std::uint64_t> chaos_seed;
};
Threads threads();

// Where a request's units are (daemon design §6.1): the view their files are read through. A unit
// is named by what it is (`pipeline::Session::unit`), view included, so the editor view's units
// are apart from the disk view's and a keystroke never turns a build's unit red.
struct Units {
  pp::View view = pp::View::disk;
};

// Runs a request in `session` (#63), reading files through `host` (which reads the view `units`
// names). `stopped` is set when `stop` stopped it. `tracer` gets the events of its engine requests.
Done run(const Request& r, pp::Host& host, pipeline::Session& session, const Stop& stop, bool& stopped,
         Units units = {}, engine::Tracer* tracer = nullptr, std::vector<pipeline::Message>* diagnostics = nullptr);

// The path a request's scope is found from (§2): its first source file, else its first input,
// else nothing (the working directory). Relative to the request's `cwd`.
std::optional<std::string> first_input(std::span<const std::string> argv);

// The translation units a request compiles, as absolute, lexically normal paths (the editor's
// names for them); none when its command line is malformed.
std::vector<std::string> sources_of(const Request& r);

// The `-fsyntax-only` request for one of `r`'s units keeps preprocessing and language options
// and warning controls. It spells `source` (absolute and lexically normal) as `r` spells it.
// Returns nothing when `r` does not compile `source`.
std::optional<Request> check_one(const Request& r, std::string_view source);

// The check of `source` (absolute) with another compiler's command line (`compile_commands.json`'s,
// daemon design §6.4; `args` without the compiler's name), relative to `cwd`. It keeps supported
// preprocessing options, language modes and warning controls, as for `check_one`.
Request check_command(std::span<const std::string> args, std::string cwd, std::string_view source,
                      std::vector<std::pair<std::string, std::string>> env);

// Splits a response file's text into arguments: whitespace separates them, and quotes and
// backslashes escape as in a shell's words.
std::vector<std::string> split_words(std::string_view text);

// Writes the requested files, adding any write errors to the reply.
void write_outputs(Done& d);

// Writes the outputs and prints stdout and stderr; the exit status. A failed write is reported on
// stderr after the request's own diagnostics, with status 1.
int finish(Done& d);

// Go-to-definition (#170): in the unit of `r`'s first source, the place where the entity named at
// byte `offset` of `file` (absolute: the source or a header it includes) is first declared.
std::optional<pipeline::FileOffset> definition(const Request& r, pp::Host& host, pipeline::Session& session,
                                               const std::string& file, std::uint32_t offset, Units units = {});

}  // namespace ycxx::compile

namespace ycxx::compile {
namespace {

// `pedantic` selects no warning: ycxx accepts the extensions it implements (docs/EXTENSIONS.md)
// silently. Tests pass `-Wno-pedantic` so that the oracles accept them under `-pedantic-errors`.
enum class WarningFlag : std::uint8_t {
  all, extra, multichar, attributes, sized_deallocation, constant_conversion, enum_too_large,
  bit_field_width, overflow, literal_range, pedantic, deprecated, count
};

struct WarningSelection {
  WarningFlag flag;
  bool enabled;
  bool as_error;
};

std::optional<WarningSelection> warning_option(std::string_view arg) {
  if (!arg.starts_with("-W")) return std::nullopt;
  arg.remove_prefix(2);
  const bool enabled = !arg.starts_with("no-");
  if (!enabled) arg.remove_prefix(3);
  const bool as_error = arg.starts_with("error=");
  if (as_error) arg.remove_prefix(6);
  constexpr std::pair<std::string_view, WarningFlag> names[] = {
      {"all", WarningFlag::all}, {"extra", WarningFlag::extra}, {"multichar", WarningFlag::multichar},
      {"attributes", WarningFlag::attributes}, {"sized-deallocation", WarningFlag::sized_deallocation},
      {"constant-conversion", WarningFlag::constant_conversion},
      {"enum-too-large", WarningFlag::enum_too_large},
      {"bitfield-width", WarningFlag::bit_field_width},
      {"overflow", WarningFlag::overflow},
      {"literal-range", WarningFlag::literal_range},
      {"pedantic", WarningFlag::pedantic},
      {"deprecated", WarningFlag::deprecated}};
  for (const auto& [name, flag] : names)
    if (arg == name && (!as_error || flag == WarningFlag::enum_too_large || flag == WarningFlag::overflow ||
                        flag == WarningFlag::literal_range || flag == WarningFlag::bit_field_width ||
                        flag == WarningFlag::deprecated))
      return WarningSelection{flag, enabled, as_error};
  return std::nullopt;
}

// Warning flags affect presentation only. Requests with different selections can reuse the
// same preprocessing and semantic results.
class WarningOptions {
 public:
  void select(WarningSelection selection) {
    const auto index = std::to_underlying(selection.flag);
    if (selection.as_error) errors_[index] = selection.enabled;
    if (!selection.as_error || selection.enabled) flags_[index] = selection.enabled;
  }
  void compatibility(ast::Compatibility mode) { multichar_in_all_ = mode != ast::Compatibility::gcc; }
  void suppress_warnings() { suppress_warnings_ = true; }
  void warnings_as_errors(bool enabled) { warnings_as_errors_ = enabled; }
  void pedantic_errors() { pedantic_errors_ = true; }

  bool is_error(bool error, lex::Warning warning) const {
    if (error) return true;
    const auto promoted = [&](WarningFlag flag, bool forced = false) {
      return errors_[std::to_underlying(flag)].value_or(forced || warnings_as_errors_);
    };
    switch (warning) {
      case lex::Warning::enum_too_large: return promoted(WarningFlag::enum_too_large, pedantic_errors_);
      case lex::Warning::bit_field_width: return promoted(WarningFlag::bit_field_width);
      case lex::Warning::overflow: return promoted(WarningFlag::overflow);
      case lex::Warning::literal_range: return promoted(WarningFlag::literal_range);
      default: return warnings_as_errors_;
    }
  }

  bool emits(bool error, lex::Warning warning) const {
    if (error) return true;
    if (suppress_warnings_) return false;
    const auto selected = [this](WarningFlag flag) { return flags_[std::to_underlying(flag)]; };
    // The last selection of a flag wins. A specific warning overrides its group in either order.
    switch (warning) {
      case lex::Warning::uncontrolled: return true;
      case lex::Warning::multichar:
        return selected(WarningFlag::multichar).value_or(!multichar_in_all_ || selected(WarningFlag::all).value_or(true));
      case lex::Warning::attributes: return selected(WarningFlag::attributes).value_or(true);
      case lex::Warning::sized_deallocation:
        return selected(WarningFlag::sized_deallocation).value_or(selected(WarningFlag::extra).value_or(false));
      case lex::Warning::constant_conversion: return selected(WarningFlag::constant_conversion).value_or(true);
      case lex::Warning::enum_too_large: return selected(WarningFlag::enum_too_large).value_or(true);
      case lex::Warning::bit_field_width: return selected(WarningFlag::bit_field_width).value_or(true);
      case lex::Warning::overflow: return selected(WarningFlag::overflow).value_or(true);
      case lex::Warning::literal_range: return selected(WarningFlag::literal_range).value_or(true);
    }
    std::unreachable();
  }

  bool emits_deprecated() const {
    if (suppress_warnings_) return false;
    return flags_[std::to_underlying(WarningFlag::deprecated)].value_or(true);
  }
  bool deprecated_is_error() const {
    return errors_[std::to_underlying(WarningFlag::deprecated)].value_or(warnings_as_errors_);
  }

 private:
  std::array<std::optional<bool>, std::to_underlying(WarningFlag::count)> flags_{};
  std::array<std::optional<bool>, std::to_underlying(WarningFlag::count)> errors_{};
  bool suppress_warnings_ = false;
  bool warnings_as_errors_ = false;
  bool multichar_in_all_ = true;
  bool pedantic_errors_ = false;
};

class WarningTracer final : public engine::Tracer {
 public:
  WarningTracer(engine::Tracer& next, const WarningOptions& warnings) : next_(next), warnings_(warnings) {}

  void event(engine::TraceEvent e) noexcept override { next_.event(std::move(e)); }
  bool values() const noexcept override { return next_.values(); }
  bool starts() const noexcept override { return next_.starts(); }
  void started(engine::TraceEvent e) noexcept override { next_.started(std::move(e)); }
  bool promotes_warning(std::uint32_t category) const noexcept override {
    const auto warning = static_cast<lex::Warning>(category);
    return warnings_.emits(false, warning) && warnings_.is_error(false, warning);
  }

 private:
  engine::Tracer& next_;
  const WarningOptions& warnings_;
};

// What the c++-compatible command line asks for.
struct Options {
  enum class Stop { link, object, syntax, preprocess } stop = Stop::link;
  enum class Query { none, include, machine } query = Query::none;
  pp::Config pp;  // include paths, macros and target
  std::string deprecated_target_triple;
  WarningOptions warnings;
  bool plain_diagnostics = false;
  std::optional<bool> color_diagnostics;
  bool nostdlib = false;
  bool nostdlibxx = false;     // `-nostdlib++`: no libycxx runtime in a Darwin, hosted Linux, or hosted WASI link
  bool nostartfiles = false;   // `-nostartfiles`: omit CRT startup objects in a hosted WASI link
  bool nodefaultlibs = false;  // `-nodefaultlibs`: omit default runtime/system libraries in a hosted WASI link
  bool hosted_linux = false;   // a Linux executable with the target C runtime (#390, #1991)
  bool hosted_wasi = false;    // a WASI executable or reactor with the target WASI runtime (#2548)
  std::string sysroot;         // `--sysroot`, as written: the target's libraries too
  bool check_policies = false;
  pipeline::OptimizationMode optimization = pipeline::OptimizationMode::none;
  bool shared = false;
  bool dynamiclib = false;
  std::optional<std::string> output, interpreter, soname, install_name;
  bool dependencies = false;  // `-MD`
  std::optional<std::string> dependency_path;  // `-MF`
  std::vector<std::string> dependency_targets;  // `-MT`, in command-line order
  struct ArchiveInput {
    std::string spec;
    bool from_l_flag = false;
  };
  std::vector<std::string> sources;  // translation units
  std::vector<std::string> objects;  // objects named on the command line
  std::vector<ArchiveInput> archives;
  std::vector<pipeline::LinkOperand> operands;
  std::vector<std::string> library_dirs;  // -L directories for WebAssembly archive search
  std::vector<std::string> libraries;  // shared objects in command-line order
  std::vector<std::string> dylibs;  // explicit Mach-O dylib inputs in command-line order
  std::vector<std::string> undefined;  // names an archive link starts with as referenced
  link::wasm::options wasm_link;
  std::vector<std::string> allow_undefined_files;
  std::string exec_model;
  bool has_wasm_link_options = false;
  bool has_library_search = false;
};

Options::Query query_option(std::string_view arg) {
  if (arg == "-dumpmachine") return Options::Query::machine;
  if (arg == "-print-file-name=include") return Options::Query::include;
  return Options::Query::none;
}

bool is_source(std::string_view f) {
  for (std::string_view ext : {".cpp", ".cc", ".cxx", ".c++", ".C", ".cppm", ".ixx"})
    if (f.ends_with(ext)) return true;
  return false;
}

bool is_shared_object(std::string_view f) {
  const auto slash = f.rfind('/');
  if (slash != std::string_view::npos) f.remove_prefix(slash + 1);
  return f.ends_with(".so") || f.contains(".so.");
}

// Parses the arguments, or says why it cannot.
std::expected<Options, std::string> parse_options(std::span<const std::string_view> args) {
  Options o;
  o.pp.target = pp::native_target;
  std::vector<std::string_view> other_inputs;
  std::string_view clang_bit_field_warning;
  bool has_explicit_entry = false;
  std::string pending_wl_flag;
  using Kind = pipeline::LinkOperand::Kind;
  const auto add_operand = [&](Kind kind, std::vector<std::string>& paths, std::string_view path) {
    o.operands.push_back({kind, paths.size()});
    paths.emplace_back(path);
  };
  const auto add_archive = [&](std::string_view spec, bool from_l_flag, Kind kind = Kind::archive) {
    o.operands.push_back({kind, o.archives.size()});
    o.archives.push_back({std::string(spec), from_l_flag});
  };
  const auto parse_u64_value = [](std::string_view v, std::string_view flag) -> std::expected<std::uint64_t, std::string> {
    if (v.empty()) return std::unexpected(std::format("argument to '{}' is empty", flag));
    int base = 10;
    if (v.size() >= 2 && v[0] == '0' && (v[1] == 'x' || v[1] == 'X')) {
      base = 16;
      v.remove_prefix(2);
    }
    if (v.empty()) return std::unexpected(std::format("invalid numeric argument for '{}'", flag));
    std::uint64_t val = 0;
    auto [p, ec] = std::from_chars(v.data(), v.data() + v.size(), val, base);
    if (ec != std::errc{} || p != v.data() + v.size())
      return std::unexpected(std::format("invalid numeric argument for '{}'", flag));
    return val;
  };
  const auto apply_wasm_value_flag = [&](std::string_view flag, std::string_view val) -> std::expected<void, std::string> {
    if (val.empty()) return std::unexpected(std::format("argument to '{}' is empty", flag));
    if (flag == "-L") {
      o.library_dirs.emplace_back(val);
      o.has_library_search = true;
      return {};
    }
    if (flag == "-l") {
      add_archive(val, true);
      o.has_library_search = true;
      return {};
    }
    o.has_wasm_link_options = true;
    if (flag == "--entry" || flag == "-e") {
      o.wasm_link.entry = std::string(val);
      o.wasm_link.no_entry = false;
      has_explicit_entry = true;
      return {};
    }
    if (flag == "--export") {
      o.wasm_link.exports.emplace_back(val);
      return {};
    }
    if (flag == "--export-if-defined") {
      o.wasm_link.export_if_defined.emplace_back(val);
      return {};
    }
    if (flag == "--allow-undefined-symbol") {
      o.wasm_link.allow_undefined_symbols.emplace_back(val);
      return {};
    }
    if (flag == "--allow-undefined-file") {
      o.allow_undefined_files.emplace_back(val);
      return {};
    }
    if (flag == "-u" || flag == "--undefined") {
      o.undefined.emplace_back(val);
      return {};
    }
    if (flag == "-z") {
      if (val.starts_with("stack-size=")) {
        auto n = parse_u64_value(val.substr(11), "-z stack-size");
        if (!n) return std::unexpected(n.error());
        o.wasm_link.stack_size = *n;
        return {};
      }
      return std::unexpected(std::format("unsupported '-z' linker option '{}'", val));
    }
    if (flag == "--global-base") {
      auto n = parse_u64_value(val, flag);
      if (!n) return std::unexpected(n.error());
      o.wasm_link.global_base = *n;
      return {};
    }
    if (flag == "--initial-memory") {
      auto n = parse_u64_value(val, flag);
      if (!n) return std::unexpected(n.error());
      o.wasm_link.initial_memory = *n;
      return {};
    }
    if (flag == "--max-memory") {
      auto n = parse_u64_value(val, flag);
      if (!n) return std::unexpected(n.error());
      o.wasm_link.max_memory = *n;
      return {};
    }
    return std::unexpected(std::format("unsupported linker option '{}'", flag));
  };
  // Returns true if `tok` was recognized as a Wasm/linker option (consuming a second token via `next` if needed).
  const auto take_wasm_linker_token = [&](std::string_view tok, bool from_wl,
                                          auto&& take_next) -> std::expected<bool, std::string> {
    if (tok == "--no-entry") {
      o.wasm_link.no_entry = true;
      has_explicit_entry = true;
      o.has_wasm_link_options = true;
      return true;
    }
    if (tok == "--export-all") {
      o.wasm_link.export_all = true;
      o.has_wasm_link_options = true;
      return true;
    }
    if (tok == "--export-dynamic" || (!from_wl && tok == "-rdynamic") || (from_wl && tok == "-E")) {
      o.wasm_link.export_dynamic = true;
      o.has_wasm_link_options = true;
      return true;
    }
    if (tok == "--no-export-dynamic") {
      o.wasm_link.export_dynamic = false;
      o.has_wasm_link_options = true;
      return true;
    }
    if (tok == "--export-memory" || tok == "--no-export-memory") {
      o.wasm_link.export_memory = tok == "--export-memory";
      o.has_wasm_link_options = true;
      return true;
    }
    if (tok == "--export-table" || tok == "--no-export-table") {
      o.wasm_link.export_table = tok == "--export-table";
      o.has_wasm_link_options = true;
      return true;
    }
    if (tok == "--growable-table") {
      o.wasm_link.growable_table = true;
      o.has_wasm_link_options = true;
      return true;
    }
    if (tok == "--stack-first" || tok == "--no-stack-first") {
      o.wasm_link.stack_first = tok == "--stack-first";
      o.has_wasm_link_options = true;
      return true;
    }
    if (tok == "--allow-undefined" || tok == "--import-undefined") {
      o.wasm_link.allow_undefined = true;
      o.has_wasm_link_options = true;
      return true;
    }
    if (tok == "--gc-sections" || tok == "--no-gc-sections") {
      o.wasm_link.gc_sections = tok == "--gc-sections";
      o.has_wasm_link_options = true;
      return true;
    }
    if (tok == "--check-features" || tok == "--no-check-features") {
      o.wasm_link.check_features = tok == "--check-features";
      o.has_wasm_link_options = true;
      return true;
    }
    if (tok == "--strip-debug" || tok == "--no-strip-debug" || (from_wl && tok == "-S")) {
      o.wasm_link.strip_debug = tok != "--no-strip-debug";
      o.has_wasm_link_options = true;
      return true;
    }
    // Single-letter attached or separated options: -L, -l, -e, -u, -z
    for (std::string_view short_flag : {"-L", "-l", "-e", "-u", "-z"}) {
      if (tok == short_flag) {
        auto val = take_next(short_flag);
        if (!val) return std::unexpected(val.error());
        if (val->has_value()) {
          if (auto r = apply_wasm_value_flag(short_flag, **val); !r) return std::unexpected(r.error());
        }
        return true;
      }
      if (tok.starts_with(short_flag)) {
        std::string_view val = tok.substr(2);
        if ((short_flag == "-e" || short_flag == "-u") && val.starts_with('=')) val.remove_prefix(1);
        if (auto r = apply_wasm_value_flag(short_flag, val); !r) return std::unexpected(r.error());
        return true;
      }
    }
    // Long options accepting `--flag=value` or `--flag value`
    for (std::string_view long_flag :
         {"--entry", "--export", "--export-if-defined", "--allow-undefined-symbol", "--allow-undefined-file",
          "--undefined", "--global-base", "--initial-memory", "--max-memory"}) {
      if (tok == long_flag) {
        auto val = take_next(long_flag);
        if (!val) return std::unexpected(val.error());
        if (val->has_value()) {
          if (auto r = apply_wasm_value_flag(long_flag, **val); !r) return std::unexpected(r.error());
        }
        return true;
      }
      if (tok.starts_with(long_flag) && tok.size() > long_flag.size() && tok[long_flag.size()] == '=') {
        if (auto r = apply_wasm_value_flag(long_flag, tok.substr(long_flag.size() + 1)); !r)
          return std::unexpected(r.error());
        return true;
      }
    }
    return false;
  };
  for (std::size_t i = 0; i < args.size(); ++i) {
    std::string_view a = args[i];
    auto pp_option = pp::take_option(args, i, o.pp);
    if (!pp_option) return std::unexpected(pp_option.error());
    if (*pp_option) continue;
    // This spelling explicitly selects the existing automatic-variable initialization behavior.
    if (a == "-ftrivial-auto-var-init=uninitialized") continue;
    if (auto query = query_option(a); query != Options::Query::none) {
      if (o.query != Options::Query::machine) o.query = query;
    } else if (a == "-c") o.stop = Options::Stop::object;
    else if (a == "-fsyntax-only") o.stop = Options::Stop::syntax;
    else if (a == "-fcheck-policies") o.check_policies = true;
    else if (a == "-O0") o.optimization = pipeline::OptimizationMode::none;
    else if (a == "-fycxx-optimize=heuristic") o.optimization = pipeline::OptimizationMode::heuristic;
    else if (a == "-fycxx-optimize=solver") o.optimization = pipeline::OptimizationMode::solver;
    else if (a == "-E") o.stop = Options::Stop::preprocess;
    else if (a == "-MD") o.dependencies = true;
    else if (a.starts_with("-MF") || a.starts_with("-MT")) {
      const auto option = a.substr(0, 3);
      if (a == option && i + 1 == args.size()) return std::unexpected(std::format("argument to '{}' is missing", option));
      const auto value = a == option ? args[++i] : a.substr(option.size());
      if (value.empty()) return std::unexpected(std::format("argument to '{}' is empty", option));
      if (option == "-MF") o.dependency_path = value;
      else o.dependency_targets.emplace_back(value);
    } else if (a == "-nostdlib") o.nostdlib = true;
    else if (a == "-nostdlib++") o.nostdlibxx = true;
    else if (a == "-nostartfiles") o.nostartfiles = true;
    else if (a == "-nodefaultlibs") o.nodefaultlibs = true;
    else if (a == "-shared") o.shared = true;
    else if (a == "-dynamiclib") o.dynamiclib = true;
    else if (a == "-Wl,-soname" || a == "-Wl,--soname")
      return std::unexpected("a SONAME is required after '-Wl,-soname,'");
    else if (a.starts_with("-Wl,-soname,") || a.starts_with("-Wl,--soname,")) {
      if (o.soname) return std::unexpected("duplicate SONAME option");
      const std::string_view prefix = a.starts_with("-Wl,-soname,") ? "-Wl,-soname," : "-Wl,--soname,";
      const auto name = a.substr(prefix.size());
      if (name.contains(',')) return std::unexpected("the SONAME option takes one name");
      o.soname = name;
    } else if (a == "-Wl,-install_name") {
      return std::unexpected("an install name is required after '-Wl,-install_name,'");
    } else if (a.starts_with("-Wl,-install_name,")) {
      if (o.install_name) return std::unexpected("duplicate install-name option");
      constexpr std::string_view prefix = "-Wl,-install_name,";
      const auto name = a.substr(prefix.size());
      if (name.contains(',')) return std::unexpected("the install-name option takes one name");
      o.install_name = name;
    } else if (a == "-Wl," || a.starts_with("-Wl,")) {
      std::string_view rest = a.substr(4);
      if (rest.empty()) return std::unexpected("argument to '-Wl,' is empty");
      std::vector<std::string_view> tokens;
      while (true) {
        const auto comma = rest.find(',');
        const std::string_view part = comma == std::string_view::npos ? rest : rest.substr(0, comma);
        if (part.empty()) return std::unexpected(std::format("empty linker argument in '{}'", a));
        tokens.push_back(part);
        if (comma == std::string_view::npos) break;
        rest.remove_prefix(comma + 1);
      }
      for (std::size_t ti = 0; ti < tokens.size(); ++ti) {
        if (!pending_wl_flag.empty()) {
          const std::string flag = std::exchange(pending_wl_flag, {});
          if (auto r = apply_wasm_value_flag(flag, tokens[ti]); !r) return std::unexpected(r.error());
          continue;
        }
        auto handled = take_wasm_linker_token(
            tokens[ti], true, [&](std::string_view flag) -> std::expected<std::optional<std::string_view>, std::string> {
              if (ti + 1 < tokens.size()) return std::optional<std::string_view>(tokens[++ti]);
              pending_wl_flag = std::string(flag);
              return std::optional<std::string_view>(std::nullopt);
            });
        if (!handled) return std::unexpected(handled.error());
        if (!*handled) return std::unexpected(std::format("unsupported linker option '{}'", tokens[ti]));
      }
    } else if (a.starts_with("-mexec-model=")) {
      const std::string_view model = a.substr(13);
      if (model != "command" && model != "reactor")
        return std::unexpected(std::format("invalid value '{}' in '-mexec-model='", model));
      o.exec_model = std::string(model);
    } else if (a == "--dynamic-linker" || a.starts_with("--dynamic-linker=")) {
      if (a == "--dynamic-linker" && (i + 1 == args.size() || args[i + 1].starts_with('-')))
        return std::unexpected("argument to '--dynamic-linker' is missing");
      if (o.interpreter) return std::unexpected("duplicate '--dynamic-linker' option");
      constexpr std::string_view prefix = "--dynamic-linker=";
      o.interpreter = a == "--dynamic-linker" ? args[++i] : a.substr(prefix.size());
    } else if (a == "--target" || a.starts_with("--target=")) {
      if (a == "--target" && i + 1 == args.size()) return std::unexpected("argument to '--target' is missing");
      auto triple = a == "--target" ? args[++i] : a.substr(9);
      const ast::Target* target = ast::target_for_triple(triple);
      if (!target) return std::unexpected(std::format("unsupported target '{}'", triple));
      o.pp.target = target;
      o.deprecated_target_triple = ast::is_deprecated_target_triple(triple) ? std::string(triple) : std::string{};
    } else if (a == "-o") {
      if (i + 1 == args.size()) return std::unexpected("argument to '-o' is missing");
      o.output = std::string(args[++i]);
    } else if (a.starts_with("-o")) o.output = std::string(a.substr(2));
    else if (a.starts_with("-ftemplate-depth=")) {
      // The limit on nested template instantiations ([temp.inst]/16), as Clang and GCC spell it.
      std::uint32_t n = 0;
      auto v = a.substr(17);
      auto [p, ec] = std::from_chars(v.data(), v.data() + v.size(), n);
      if (ec != std::errc{} || p != v.data() + v.size() || n == 0) return std::unexpected(std::format("invalid value in '{}'", a));
      o.pp.template_depth = n;
    } else if (a.starts_with("-fclass-call-abi=")) {
      // Which classes pass in registers (DECISIONS §1.6): `itanium`, as upstream Clang and GCC,
      // or `apple`, as Apple Clang on arm64 Darwin.
      auto v = a.substr(17);
      if (v == "itanium") o.pp.call_triviality = ast::CallTriviality::itanium;
      else if (v == "apple") o.pp.call_triviality = ast::CallTriviality::apple;
      else return std::unexpected(std::format("invalid value in '{}'", a));
    } else if (a.starts_with("-std=")) {
      // The language is the C++26 working draft (DECISIONS §1.1).
      if (a != "-std=c++26" && a != "-std=c++2c") return std::unexpected(std::format("unsupported language standard '{}'; ycxx compiles C++26", a.substr(5)));
    }
    // Reflection and contracts are part of C++26.
    else if (a == "-pedantic-errors") o.warnings.pedantic_errors();
    else if (a == "-w") o.warnings.suppress_warnings();
    else if (a == "-Werror" || a == "-Wno-error") o.warnings.warnings_as_errors(a == "-Werror");
    else if (a == "-freflection" || a == "-fcontracts") continue;
    else if (a == "-fdiagnostics-plain-output") o.plain_diagnostics = true;
    else if (a == "-fcolor-diagnostics" || a == "-fdiagnostics-color=always") o.color_diagnostics = true;
    else if (a == "-fno-color-diagnostics" || a == "-fdiagnostics-color=never") o.color_diagnostics = false;
    else if (a == "-fdiagnostics-color=auto") o.color_diagnostics.reset();
    else if (auto warning = warning_option(a)) {
      if (warning->flag == WarningFlag::bit_field_width && (warning->as_error || warning->enabled)) clang_bit_field_warning = a;
      o.warnings.select(*warning);
    } else if (auto handled = take_wasm_linker_token(
                   a, false, [&](std::string_view flag) -> std::expected<std::optional<std::string_view>, std::string> {
                     if (i + 1 == args.size())
                       return std::unexpected(std::format("argument to '{}' is missing", flag));
                     return std::optional<std::string_view>(args[++i]);
                   });
               !handled || *handled) {
      if (!handled) return std::unexpected(handled.error());
    }
    else if (a.starts_with("-") && a != "-") return std::unexpected(std::format("unsupported option '{}'", a));
    else if (a.ends_with(".o")) add_operand(Kind::object, o.objects, a);
    else if (a.ends_with(".a")) add_archive(a, false);
    else if (is_source(a)) add_operand(Kind::source, o.sources, a);
    else other_inputs.push_back(a);
  }
  if (!pending_wl_flag.empty())
    return std::unexpected(std::format("argument to '{}' is missing", pending_wl_flag));
  if (!o.exec_model.empty() && !has_explicit_entry) {
    o.wasm_link.entry = o.exec_model == "reactor" ? "_initialize" : "_start";
    o.wasm_link.no_entry = false;
  }
  if (o.pp.compatibility == ast::Compatibility::gcc && !clang_bit_field_warning.empty())
    return std::unexpected(std::format("unsupported option '{}'", clang_bit_field_warning));
  o.warnings.compatibility(o.pp.compatibility);
  if (!o.pp.target)
    return std::unexpected("no default target for this build. Use '--target=x86_64-pc-linux-gnu' or '--target=arm64-apple-darwin'");
  if ((o.has_wasm_link_options || !o.exec_model.empty()) && !o.pp.target->is_wasm())
    return std::unexpected("WebAssembly linker options require a WebAssembly target");
  if (o.has_library_search && !o.pp.target->is_wasm())
    return std::unexpected("'-L'/'-l' library search is only supported for WebAssembly targets");
  if (o.query != Options::Query::none) return o;
  if (!o.pp.target->code_generation && (o.stop == Options::Stop::link || o.stop == Options::Stop::object))
    return std::unexpected(std::format("code generation for '{}' is not implemented yet; use '-fsyntax-only' or '-E', "
                                       "or '--target=x86_64-pc-linux-gnu'", o.pp.target->triple));
  const bool linux_link = o.pp.target == &ast::x86_64_linux && o.stop == Options::Stop::link;
  const bool darwin_link = o.pp.target == &ast::aarch64_darwin && o.stop == Options::Stop::link;
  const bool aarch64_linux_link = o.pp.target == &ast::aarch64_linux && o.stop == Options::Stop::link;
  const bool wasm_link = o.pp.target->is_wasm() && o.stop == Options::Stop::link;
  o.hosted_wasi = wasm_link && o.pp.target->operating_system == ast::OperatingSystem::wasi && !o.nostdlib;
  o.sysroot = o.pp.sysroot;
  if (o.dynamiclib && !darwin_link) return std::unexpected("'-dynamiclib' requires an arm64 Darwin link");
  o.shared = o.shared || o.dynamiclib;
  if (o.shared && !linux_link && !aarch64_linux_link && !darwin_link)
    return std::unexpected("'-shared' requires a Linux or arm64 Darwin link");
  if (o.soname && !o.shared) return std::unexpected("the SONAME option requires '-shared'");
  if (o.soname && !linux_link && !aarch64_linux_link) return std::unexpected("the SONAME option requires Linux shared output");
  const bool darwin_shared = darwin_link && o.shared;
  if (o.install_name && !darwin_shared)
    return std::unexpected("the install-name option requires arm64 Darwin shared output");
  if (o.interpreter && ((!linux_link && !aarch64_linux_link) || o.shared))
    return std::unexpected("'--dynamic-linker' requires a Linux executable link");
  for (std::string_view path : other_inputs) {
    if (darwin_link && !o.shared && path.ends_with(".dylib")) o.dylibs.emplace_back(path);
    else if (is_shared_object(path) || o.interpreter || (o.shared && path.ends_with(".dylib")))
      o.libraries.emplace_back(path);
    else if (path.ends_with(".dylib"))
      return std::unexpected("Mach-O dylib inputs require an arm64 Darwin executable link");
    else return std::unexpected(std::format("'{}': unknown kind of input file", path));
  }
  if (o.shared) {
    if (!o.archives.empty() || !o.libraries.empty())
      return std::unexpected("'-shared' does not support archive or shared object inputs");
    if (!o.nostdlib) return std::unexpected("'-shared' requires '-nostdlib'");
    if (!o.sources.empty() && o.pp.pic == 0)
      return std::unexpected("'-shared' source compilation requires '-fPIC' or '-fpic'");
    if (o.check_policies) return std::unexpected("'-shared' does not support '-fcheck-policies'");
    auto& name = darwin_shared ? o.install_name : o.soname;
    if (!name) name = std::filesystem::path(o.output.value_or("a.out")).filename().native();
    if (name->empty() || name->contains('\0') || (!darwin_shared && name->contains('/')))
      return std::unexpected(darwin_shared ? "invalid Mach-O dylib install name" : "invalid ELF shared object SONAME");
  }
  // Without '-nostdlib', a Linux executable links the target C runtime (#390, #1991).
  o.hosted_linux = (linux_link || aarch64_linux_link) && !o.nostdlib && !o.shared;
  if (o.hosted_linux && linux_link && !o.sysroot.empty())
    return std::unexpected("'--sysroot' is not supported for hosted x86-64 Linux links yet; their C runtime is the one "
                           "ycxx was built with");
  if (o.hosted_linux && linux_link && pipeline::linux_runtime().interpreter.empty())
    return std::unexpected("hosted Linux linking needs a ycxx built on x86-64 Linux. Use '-nostdlib' for a freestanding executable");
  if (o.hosted_linux && o.interpreter)
    return std::unexpected("'--dynamic-linker' requires '-nostdlib'; a hosted Linux link uses the target loader");
  if (!o.archives.empty()) {
    if (!linux_link && !darwin_link && !aarch64_linux_link && !wasm_link)
      return std::unexpected("archive inputs require an executable link");
    if (!o.hosted_linux && (o.interpreter || !o.libraries.empty()))
      return std::unexpected("archive inputs cannot be combined with explicit Linux dynamic linking");
    if (o.sources.empty() && o.objects.empty()) {
      const bool wasm_archive_only_ok =
          wasm_link && (!o.undefined.empty() || !o.wasm_link.exports.empty() ||
                        !o.wasm_link.export_if_defined.empty() || !o.wasm_link.no_entry);
      if (!wasm_archive_only_ok)
        return std::unexpected("an archive link requires at least one source or ordinary object");
    }
  }
  if (!o.libraries.empty() && !linux_link && !aarch64_linux_link)
    return std::unexpected("shared object inputs require a Linux executable link");
  if (!o.hosted_linux && (o.interpreter || !o.libraries.empty())) {
    if (!o.nostdlib) return std::unexpected("explicit Linux dynamic linking requires '-nostdlib'");
    if (!o.interpreter || !o.interpreter->starts_with('/') || o.interpreter->contains('\0'))
      return std::unexpected("Linux dynamic linking requires an absolute '--dynamic-linker' path");
    if (o.libraries.empty()) return std::unexpected("Linux dynamic linking requires an explicit shared object");
  }
  if (o.pp.target->object_format != ast::ObjectFormat::elf &&
      o.pp.target->object_format != ast::ObjectFormat::wasm && !darwin_shared && o.nostdlib)
    return std::unexpected("unsupported option '-nostdlib'");
  if (!o.pp.target->is_wasm() && o.nostartfiles) return std::unexpected("unsupported option '-nostartfiles'");
  if (!o.pp.target->is_wasm() && o.nodefaultlibs) return std::unexpected("unsupported option '-nodefaultlibs'");
  if (o.pp.call_triviality == ast::CallTriviality::apple && !o.pp.target->apple_calls)
    return std::unexpected("invalid value in '-fclass-call-abi=apple'");
  if (o.sources.empty() && o.objects.empty() && !(wasm_link && !o.archives.empty()))
    return std::unexpected("no input files");
  // An executable for arm64 macOS links libycxx's runtime after the operands (#842).
  if (darwin_link && !darwin_shared && !o.nostdlibxx) {
    for (const auto& archive : pipeline::darwin_runtime().archives)
      add_archive(archive, false, Kind::darwin_runtime_archive);
    o.undefined = pipeline::darwin_runtime().undefined;
  }
  if (o.output && o.stop == Options::Stop::object && o.sources.size() > 1)
    return std::unexpected("cannot specify '-o' with '-c' and several input files");
  if (!o.dependencies && (o.dependency_path || !o.dependency_targets.empty()))
    return std::unexpected("'-MF' and '-MT' require '-MD'");
  if (o.dependencies && (o.stop != Options::Stop::object || o.sources.empty()))
    return std::unexpected("'-MD' requires an object-producing '-c' invocation");
  if (o.dependency_path && o.sources.size() > 1)
    return std::unexpected("cannot specify '-MF' with several input files");
  return o;
}

std::vector<std::string_view> views(std::span<const std::string> argv) {
  return argv | std::views::transform([](const std::string& a) { return std::string_view(a); }) | std::ranges::to<std::vector>();
}

// A path of the request, as the daemon or this process opens it: relative to the request's `cwd`.
std::string in_cwd(const Request& r, const std::string& path) {
  if (path.starts_with('/') || r.cwd.empty()) return path;
  return (std::filesystem::path(r.cwd) / path).native();
}

pp::Config preprocessing_config(pp::Config config, const Request& r) {
  auto sdk = std::ranges::find_if(r.env, [](const auto& entry) { return entry.first == "SDKROOT"; });
  std::string sdkroot;
  if (sdk != r.env.end() && !sdk->second.empty()) sdkroot = in_cwd(r, sdk->second);
  return pp::with_system_dirs(std::move(config), r.cwd, sdkroot);
}

std::optional<std::string> read_disk(const std::string& path) {
  std::ifstream in(path, std::ios::binary);
  if (!in) return std::nullopt;
  return std::string{std::istreambuf_iterator<char>(in), {}};
}

// Configured Darwin runtime inputs share snapshots while their size and mtime match.
// Explicit archive operands take a fresh snapshot per request (#951).
std::optional<obj::archive::input> read_archive(const std::string& name, const std::string& path,
                                               bool configured_runtime) {
  struct entry {
    std::uintmax_t size;
    std::filesystem::file_time_type modified;
    std::shared_ptr<const std::string> bytes;
  };
  static std::mutex mutex;
  static std::map<std::string, entry, std::less<>> cache;
  std::error_code ec;
  const auto size = std::filesystem::file_size(path, ec);
  if (ec) return std::nullopt;
  std::filesystem::file_time_type modified{};
  if (configured_runtime) {
    modified = std::filesystem::last_write_time(path, ec);
    if (ec) return std::nullopt;
    std::lock_guard lock(mutex);
    if (const auto it = cache.find(path); it != cache.end() && it->second.size == size && it->second.modified == modified)
      return obj::archive::input(name, it->second.bytes);
  }
  auto text = read_disk(path);
  if (!text) return std::nullopt;
  if (!configured_runtime) return obj::archive::input(name, std::move(*text));
  auto bytes = std::make_shared<const std::string>(std::move(*text));
  std::lock_guard lock(mutex);
  cache.insert_or_assign(path, entry{size, modified, bytes});
  return obj::archive::input(name, std::move(bytes));
}

// Warning policy applies once to the whole diagnostic. Editor clients receive that same
// selected record, including its sources and notes, before the terminal presentation step.
class Renderer {
 public:
  Renderer(std::string& err, std::string_view path, const Options& options, bool terminal,
           std::vector<pipeline::Message>* diagnostics = nullptr)
      : err_(err), path_(path), options_(options), diagnostics_(diagnostics),
        colors_(!options.plain_diagnostics && options.color_diagnostics.value_or(terminal)) {}

  bool diagnostic(const pipeline::Message& m) {
    if (!options_.warnings.emits(m.error, m.warning)) return false;
    const bool error = options_.warnings.is_error(m.error, m.warning);
    if (diagnostics_) {
      auto& out = diagnostics_->emplace_back(m);
      out.error = error;
      if (out.where.empty()) out.where = path_;
      return error;
    }

    pipeline::render_diagnostic(err_, m, path_, error, options_.plain_diagnostics, colors_);
    return error;
  }

  void file_level(std::string_view message) { diagnostic({std::nullopt, true, std::string(message), {}}); }

 private:
  std::string& err_;
  std::string_view path_;
  const Options& options_;
  std::vector<pipeline::Message>* diagnostics_;
  bool colors_;
};

// The object a `-c` without `-o` writes: the source's file name with `.o`.
std::filesystem::path object_name(const std::string& source) {
  return std::filesystem::path(source).filename().replace_extension(".o");
}

// Preprocesses one source to `d.out` (`-E`), with no engine work; false after reporting errors.
bool preprocess_unit(Done& d, const pp::Config& config, const Options& options, bool terminal, const std::string& path,
                     const std::string& text) {
  pp::Session& ps = pp::session_for(config);
  std::unique_lock lock(ps.mutex);
  auto [out, messages] = pp::preprocess_to_text(ps, text, path);
  lock.unlock();
  d.out += out;
  bool errors = false;
  Renderer render(d.err, path, options, terminal);
  for (const pp::Message& m : messages)
    errors |= render.diagnostic({std::nullopt, m.error, m.text, std::format("{}:{}:{}", m.file, m.line, m.column), 0, m.warning});
  return !errors;
}

std::int32_t fail(Done& d, std::string_view message) {
  std::format_to(std::back_inserter(d.err), "ycxx: error: {}\n", message);
  return d.exit_status = 1;
}

Done answer_query(const Options& options) {
  Done d;
  std::string_view answer = options.pp.target->triple;
  if (options.query == Options::Query::include) {
    answer = pp::resource_include_dir(*options.pp.target);
    std::error_code ec;
    if (!std::filesystem::is_directory(std::filesystem::path(answer), ec)) {
      fail(d, std::format("compiler resource include directory is unavailable: '{}'", answer));
      return d;
    }
  }
  d.out = std::format("{}\n", answer);
  return d;
}

}  // namespace

std::optional<Done> driver_query(std::span<const std::string> argv) {
  if (!std::ranges::any_of(argv, [](std::string_view arg) { return query_option(arg) != Options::Query::none; }))
    return std::nullopt;
  auto opts = parse_options(views(argv));
  if (!opts) {
    Done d;
    fail(d, opts.error());
    return d;
  }
  if (opts->query == Options::Query::none) return std::nullopt;
  return answer_query(*opts);
}

std::vector<std::pair<std::string, std::string>> environment_now() {
  std::vector<std::pair<std::string, std::string>> env;
  for (std::string_view name : environment)
    if (const char* v = std::getenv(std::string(name).c_str())) env.emplace_back(name, v);
  return env;
}

bool diagnostic_terminal() {
  const char* term = std::getenv("TERM");
  const char* no_color = std::getenv("NO_COLOR");
  return ::isatty(STDERR_FILENO) && (!term || std::string_view(term) != "dumb") && (!no_color || !*no_color);
}

Threads threads() {
  // A value that is not a decimal number is ignored, with a warning: a test that asks for chaos
  // must not silently run without it.
  auto number = [](const char* name) -> std::optional<std::uint64_t> {
    const char* v = std::getenv(name);
    if (!v || !*v) return std::nullopt;
    std::uint64_t n = 0;
    auto [p, ec] = std::from_chars(v, v + std::strlen(v), n);
    if (ec != std::errc{} || *p != '\0') {
      std::println(std::cerr, "ycxx: warning: ignoring {}='{}': not a decimal number", name, v);
      return std::nullopt;
    }
    return n;
  };
  Threads t;
  t.count = std::max(1u, std::thread::hardware_concurrency());
  if (auto n = number("YCXX_THREADS"); n && *n > 0) t.count = static_cast<unsigned>(std::min<std::uint64_t>(*n, 256));
  t.chaos_seed = number("YCXX_CHAOS_SEED");
  return t;
}

std::optional<std::string> first_input(std::span<const std::string> argv) {
  auto opts = parse_options(views(argv));
  if (!opts || opts->query != Options::Query::none) return std::nullopt;
  if (!opts->sources.empty()) return opts->sources.front();
  if (!opts->objects.empty()) return opts->objects.front();
  return std::nullopt;
}

namespace {

std::string absolute_in(const Request& r, std::string_view path) {
  std::filesystem::path p(path);
  if (p.is_relative() && !r.cwd.empty()) p = std::filesystem::path(r.cwd) / p;
  return p.lexically_normal().generic_string<char>();
}

// Quote a file name in a make rule. A semicolon is read during both recipe splitting and
// file-name parsing. Ninja's gcc depfile reader uses a smaller grammar for unusual names.
// An explicit `-MT` supplies make syntax and is written literally.
std::optional<std::size_t> append_make_path(std::string& rule, std::string_view path, bool target = false) {
  if (path.find_first_of("\r\n") != path.npos) return std::nullopt;
  std::size_t backslashes = 0;
  for (char c : path) {
    if (c == ';') rule.append(3 * backslashes + 3, '\\');
    else if (c == ' ' || c == '\t' || c == '#' || c == ':' || c == '*' || c == '?' || c == '[' ||
             (target ? c == '%' : c == '|'))
      rule.append(backslashes + 1, '\\');
    else if (c == '$') rule += '$';
    rule += c;
    backslashes = c == '\\' ? backslashes + 1 : 0;
  }
  return backslashes;
}

std::expected<DependencyFile, std::string> make_dependencies(
    const Request& r, const Options& opts, const std::string& object, const std::vector<std::string>& dependencies) {
  DependencyFile out;
  out.path = opts.dependency_path
                 ? *opts.dependency_path
                 : std::filesystem::path(object).replace_extension(".d").native();
  const auto bad_path = std::unexpected("a dependency path cannot contain a newline");
  if (opts.dependency_targets.empty()) {
    const auto trailing = append_make_path(out.rule, object, true);
    if (!trailing) return bad_path;
    out.rule.append(*trailing, '\\');
  }
  for (const std::string& target : opts.dependency_targets) {
    if (target.find_first_of("\r\n") != target.npos) return std::unexpected("'-MT' cannot contain a newline");
    if (!out.rule.empty()) out.rule += ' ';
    out.rule += target;
  }
  out.rule += ':';
  // Use the preprocessor's physical main path and each header's first observed spelling.
  std::set<std::string> seen;
  std::size_t trailing = 0;
  for (const std::string& path : dependencies) {
    if (!seen.insert(absolute_in(r, path)).second) continue;
    out.rule.append(trailing, '\\');
    out.rule += ' ';
    const auto slashes = append_make_path(out.rule, path);
    if (!slashes) return bad_path;
    trailing = *slashes;
  }
  // Keep a final backslash separate from the newline so it cannot continue the rule.
  if (trailing != 0) out.rule += ' ';
  out.rule += '\n';
  return out;
}

// The writers replace the leaf, including a symlink there. Resolve the parent as the
// filesystem does so paths through directory aliases name the same destination.
std::optional<std::filesystem::path> output_destination(const std::filesystem::path& path) {
  std::error_code ec;
  const auto parent = path.parent_path();
  auto directory = std::filesystem::canonical(parent.empty() ? std::filesystem::path(".") : parent, ec);
  if (ec) return std::nullopt;
  return directory / path.filename();
}

std::optional<struct stat> output_entry(const std::filesystem::path& path) {
  struct stat status{};
  if (::lstat(path.c_str(), &status) != 0) return std::nullopt;
  return status;
}

bool same_inode(const struct stat& a, const struct stat& b) {
  return a.st_dev == b.st_dev && a.st_ino == b.st_ino;
}

// Stage a complete rule beside its destination, using a unique temporary file for each writer.
std::expected<std::filesystem::path, std::string> stage_dependencies(
    const DependencyFile& dep, const std::filesystem::path& path) {
  std::error_code ec;
  using std::filesystem::file_type;
  const auto type = std::filesystem::symlink_status(path, ec).type();
  if (type != file_type::regular && type != file_type::symlink && type != file_type::not_found)
    return std::unexpected(std::format("cannot write dependency file '{}'", dep.path));
  auto staging = (path.parent_path() / ".ycxx-dep-XXXXXX").native();
  const int fd = ::mkstemp(staging.data());
  if (fd < 0) return std::unexpected(std::format("cannot open dependency file '{}' for writing", dep.path));
  if (std::FILE* stream = ::fdopen(fd, "wb")) {
    const auto written = std::fwrite(dep.rule.data(), 1, dep.rule.size(), stream);
    if (std::fclose(stream) == 0 && written == dep.rule.size()) return std::filesystem::path(staging);
  } else ::close(fd);
  std::filesystem::remove(staging, ec);
  return std::unexpected(std::format("cannot write dependency file '{}'", dep.path));
}

// Publish a complete regular object with the usual creation permissions. Devices and pipes
// still use the ordinary writer and have no newly installed file to retire.
std::expected<std::optional<struct stat>, std::string> write_paired_object(
    const Output& output, const std::filesystem::path& path) {
  std::error_code ec;
  using std::filesystem::file_type;
  const auto type = std::filesystem::symlink_status(path, ec).type();
  if (type != file_type::regular && type != file_type::symlink && type != file_type::not_found) {
    if (auto error = pipeline::write_file(path, output.bytes, output.executable)) return std::unexpected(*error);
    return std::nullopt;
  }

  auto name = (path.parent_path() / ".ycxx-obj-XXXXXX").native();
  if (!::mkdtemp(name.data())) return std::unexpected(std::format("cannot stage object file '{}'", output.path));
  const std::filesystem::path directory(name);
  const auto staged = directory / "object";
  const auto entry = pipeline::write_file(staged, output.bytes, output.executable) ? std::nullopt : output_entry(staged);
  const bool ready = entry && S_ISREG(entry->st_mode);
  std::error_code install;
  if (ready) std::filesystem::rename(staged, path, install);
  if (!ready || install) std::filesystem::remove(staged, ec);
  std::filesystem::remove(directory, ec);
  if (!ready) return std::unexpected(std::format("cannot stage object file '{}'", output.path));
  if (install) return std::unexpected(std::format("cannot write '{}': {}", output.path, install.message()));
  return entry;
}

std::optional<std::string> write_object_and_dependencies(const Output& output, const DependencyFile& dep) {
  const auto object_path = output_destination(output.path);
  if (!object_path) return std::format("cannot open '{}' for writing", output.path);
  const auto dep_path = output_destination(dep.path);
  if (!dep_path) return std::format("cannot open dependency file '{}' for writing", dep.path);
  constexpr auto collision = "the dependency file and object output must be different paths";
  if (*object_path == *dep_path) return collision;
  // A single link proves two spellings name one existing entry. Distinct links can share an inode.
  if (const auto before = output_entry(*object_path); before && before->st_nlink == 1) {
    if (const auto existing = output_entry(*dep_path); existing && same_inode(*before, *existing)) return collision;
  }
  auto staged = stage_dependencies(dep, *dep_path);
  if (!staged) return staged.error();

  std::error_code ec;
  const auto published = write_paired_object(output, *object_path);
  if (!published) {
    std::filesystem::remove(*staged, ec);
    return published.error();
  }
  std::string error;
  const auto existing = output_entry(*dep_path);
  if (*published && existing && same_inode(**published, *existing)) {
    // The second spelling can resolve to the fresh object on a case-insensitive filesystem.
    error = collision;
  } else {
    std::filesystem::rename(*staged, *dep_path, ec);
    if (!ec) return std::nullopt;
    error = std::format("cannot write dependency file '{}': {}", dep.path, ec.message());
  }
  // A fresh object with an old depfile could make the next build miss required work.
  const auto current = output_entry(*object_path);
  if (*published && current && same_inode(**published, *current)) {
    std::filesystem::remove(*object_path, ec);
    if (ec) error += std::format(" (cannot remove newly written object '{}': {})", output.path, ec.message());
  }
  std::filesystem::remove(*staged, ec);
  return error;
}

}  // namespace

std::vector<std::string> sources_of(const Request& r) {
  auto opts = parse_options(views(r.argv));
  if (!opts || opts->query != Options::Query::none) return {};
  return opts->sources | std::views::transform([&](const std::string& s) { return absolute_in(r, s); }) |
         std::ranges::to<std::vector>();
}

std::vector<std::string> split_words(std::string_view text) {
  std::vector<std::string> out;
  std::string cur;
  bool in_word = false;
  char quote = 0;
  for (std::size_t i = 0; i < text.size(); ++i) {
    char c = text[i];
    if (quote) {
      if (c == quote) quote = 0;
      else if (c == '\\' && quote == '"' && i + 1 < text.size()) cur += text[++i];
      else cur += c;
    } else if (c == '\'' || c == '"') {
      quote = c;
      in_word = true;
    } else if (c == '\\' && i + 1 < text.size()) {
      cur += text[++i];
      in_word = true;
    } else if (std::isspace(static_cast<unsigned char>(c))) {
      if (in_word) out.push_back(std::exchange(cur, {}));
      in_word = false;
    } else {
      cur += c;
      in_word = true;
    }
  }
  if (in_word) out.push_back(cur);
  return out;
}

namespace {

// A check keeps preprocessing options, template depth, class call ABI, warning controls and
// policy checking. With `std` it also keeps the language standard. Another compiler may name one
// ycxx does not take.
void checking_options(std::span<const std::string_view> args, bool std, std::vector<std::string>& out) {
  pp::Config scratch;
  for (std::size_t i = 0; i < args.size(); ++i) {
    // Dependency-output operands are not options of the syntax check, even if they start with '-'.
    if (args[i] == "-MF" || args[i] == "-MT") {
      ++i;
      continue;
    }
    const std::size_t from = i;
    if (auto taken = pp::take_option(args, i, scratch); taken && *taken) {
      for (std::size_t k = from; k <= i; ++k) out.emplace_back(args[k]);
    } else if (args[i] == "--target" && i + 1 < args.size()) {
      if (ast::target_for_triple(args[i + 1])) {
        out.emplace_back(args[i]);
        out.emplace_back(args[i + 1]);
      }
      ++i;
    } else if (args[i].starts_with("--target=")) {
      if (ast::target_for_triple(args[i].substr(9))) out.emplace_back(args[i]);
    } else if (args[i] == "-o" || args[i] == "--dynamic-linker" || args[i] == "-L" || args[i] == "-l" ||
               args[i] == "-e" || args[i] == "--entry" || args[i] == "--export" ||
               args[i] == "--export-if-defined" || args[i] == "-u" || args[i] == "--undefined" || args[i] == "-z" ||
               args[i] == "--global-base" || args[i] == "--initial-memory" || args[i] == "--max-memory" ||
               args[i] == "--allow-undefined-symbol" || args[i] == "--allow-undefined-file") {
      if (i + 1 < args.size()) ++i;
    } else if ((std && args[i].starts_with("-std=")) || args[i].starts_with("-ftemplate-depth=") ||
               args[i].starts_with("-fclass-call-abi=") || args[i].starts_with("-fcompat=") || args[i] == "-fcompat" ||
               warning_option(args[i]) || args[i] == "-w" || args[i] == "-Werror" || args[i] == "-Wno-error" ||
               args[i] == "-fcheck-policies") {
      out.emplace_back(args[i]);
    }
  }
}

}  // namespace

Request check_command(std::span<const std::string> args, std::string cwd, std::string_view source,
                      std::vector<std::pair<std::string, std::string>> env) {
  Request one{{}, std::move(cwd), std::move(env), 0};
  checking_options(views(std::vector<std::string>(args.begin(), args.end())), false, one.argv);
  one.argv.emplace_back("-fsyntax-only");
  one.argv.emplace_back(source);
  return one;
}

std::optional<Request> check_one(const Request& r, std::string_view source) {
  auto opts = parse_options(views(r.argv));
  if (!opts || opts->query != Options::Query::none) return std::nullopt;
  auto spelled = std::ranges::find_if(opts->sources, [&](const std::string& s) { return absolute_in(r, s) == source; });
  if (spelled == opts->sources.end()) return std::nullopt;
  Request one{{}, r.cwd, r.env, r.build_time};
  // The preprocessing and language options, as given; the action, the output and the other
  // inputs are this request's own.
  checking_options(views(r.argv), true, one.argv);
  one.argv.emplace_back("-fsyntax-only");
  one.argv.push_back(*spelled);
  return one;
}

// The c++-compatible front: `[-c|-fsyntax-only|-E] [-o out] [-std=c++26] a.cpp...`. Exits 0 on
// success and 1 on any error in the input or the command line.
Done run(const Request& r, pp::Host& host, pipeline::Session& session, const Stop& stop, bool& stopped,
         Units units, engine::Tracer* tracer, std::vector<pipeline::Message>* diagnostics) {
  Done d;
  stopped = false;
  auto opts = parse_options(views(r.argv));
  if (!opts) {
    fail(d, opts.error());
    return d;
  }
  if (opts->query != Options::Query::none) return answer_query(*opts);
  if (!opts->deprecated_target_triple.empty() && opts->warnings.emits_deprecated()) {
    if (opts->warnings.deprecated_is_error()) {
      d.err += std::format(
          "ycxx: error: argument '--target={}' is deprecated, use '--target={}' instead [-Werror,-Wdeprecated]\n",
          opts->deprecated_target_triple, opts->pp.target->triple);
      d.exit_status = 1;
      return d;
    }
    d.err += std::format(
        "ycxx: warning: argument '--target={}' is deprecated, use '--target={}' instead [-Wdeprecated]\n",
        opts->deprecated_target_triple, opts->pp.target->triple);
  }
  if (opts->pp.target->is_wasm() && !opts->pp.nostdinc && !opts->pp.nostdincxx &&
      (opts->pp.target->architecture == ast::Architecture::wasm64 || !opts->pp.freestanding)) {
    // When explicit `<dir>/libycxx.a` or `-L <dir> -lycxx` is passed on the CLI (as in external
    // harnesses), also add `<dir>/generated/include` as a system include directory if present.
    std::error_code ec;
    auto add_generated_include = [&](const std::filesystem::path& dir) {
      const std::filesystem::path gen = dir / "generated/include";
      if (std::filesystem::is_directory(gen, ec)) {
        const std::string gen_str = gen.lexically_normal().generic_string<char>();
        if (!std::ranges::contains(opts->pp.angle_dirs, gen_str)) opts->pp.angle_dirs.push_back(gen_str);
      }
    };
    for (const auto& entry : opts->archives) {
      if (entry.from_l_flag) continue;
      const std::filesystem::path ap(in_cwd(r, entry.spec));
      if (ap.filename() != "libycxx.a") continue;
      add_generated_include(ap.parent_path());
    }
    for (const std::string& dir : opts->library_dirs) {
      const std::filesystem::path d(in_cwd(r, dir));
      if (std::filesystem::is_regular_file(d / "libycxx.a", ec)) {
        add_generated_include(d);
        break;
      }
    }
  }
  pp::Config config = preprocessing_config(std::move(opts->pp), r);
  config.view = units.view;
  pp::Session& ps = pp::configure(config, host);
  auto stats = [&] {
    std::lock_guard lock(ps.mutex);
    return ps.stats;
  };
  const pp::Session::Stats before = stats();
  auto count_regions = [&] {
    const pp::Session::Stats after = stats();
    d.report.regions_computed = after.computed - before.computed;
    d.report.regions_reused = after.reused - before.reused;
  };
  bool failed = false;
  if (opts->stop == Options::Stop::preprocess) {
    for (const std::string& s : opts->sources) {
      auto text = host.read(absolute_in(r, s));  // never through a host's working directory: requests run at once
      if (!text) {
        Renderer(d.err, s, *opts, r.color_diagnostics, diagnostics)
            .diagnostic(pipeline::unreadable_source_diagnostic(s));
        failed = true;
        continue;
      }
      failed = !preprocess_unit(d, config, *opts, r.color_diagnostics, s, *text) || failed;
    }
    count_regions();
    if (failed) d.exit_status = 1;
    return d;
  }

  // The units, named by what they are (#139), and the whole request as one root.
  pipeline::BuildKey key;
  key.check_policies = opts->check_policies;
  key.optimization = opts->optimization;
  key.until = opts->stop == Options::Stop::syntax ? pipeline::Until::syntax
              : opts->stop == Options::Stop::object ? pipeline::Until::object
                                                    : pipeline::Until::link;
  key.want_dependencies = opts->dependencies;
  for (const std::string& s : opts->sources)
    key.units.push_back(session.unit({s, r.cwd, config, object_name(s).native()}));
  std::filesystem::path out = opts->output.value_or("a.out");
  // An unusable link input is reported after the units' diagnostics, and only when they compiled.
  std::optional<std::string> bad_input;
  if (key.until == pipeline::Until::link) {
    std::vector<obj::object> objects;
    std::vector<obj::archive::input> archives;
    // Snapshot disk inputs at ingress, outside the file table (§5.2).
    using Kind = pipeline::LinkOperand::Kind;
    std::optional<pipeline::HostedLinuxInputs> hosted;
    // An AArch64 shared object is written by the hosted linker, from the operands alone (#1991).
    if (opts->shared && config.target == &ast::aarch64_linux) {
      hosted.emplace();
      hosted->options.soname = opts->soname;
      for (const auto [kind, index] : opts->operands) {
        if (kind == Kind::source) {
          hosted->operands.push_back({true, index});
          continue;
        }
        const auto& path = opts->objects[index];
        auto file = read_archive(path, in_cwd(r, path), false);
        if (!file) {
          bad_input = std::format("cannot read '{}'", path);
          break;
        }
        if (link::elf::hosted::classify(file->bytes()) != link::elf::hosted::input_kind::object) {
          bad_input = std::format("'{}': expected an ELF relocatable object", path);
          break;
        }
        hosted->operands.push_back({false, hosted->files.size()});
        hosted->files.push_back({link::elf::hosted::input_kind::object, std::move(*file)});
      }
    } else if (opts->hosted_linux) {
      hosted.emplace();
      // AArch64's runtime is found at run time, beside this binary and under the sysroot.
      const std::string sysroot = opts->sysroot.empty() ? std::string() : in_cwd(r, opts->sysroot);
      std::expected<pipeline::LinuxRuntime, std::string> found =
          config.target == &ast::aarch64_linux
              ? pipeline::aarch64_linux_runtime(pp::detail::executable_path().value_or(""), sysroot)
              : std::expected<pipeline::LinuxRuntime, std::string>(pipeline::linux_runtime());
      if (!found) bad_input = found.error();
      const pipeline::LinuxRuntime runtime = found.value_or(pipeline::LinuxRuntime{});
      hosted->options.interpreter = runtime.interpreter;
      if (!opts->nostdlibxx) {
        hosted->options.undefined = runtime.undefined;
        hosted->options.export_dynamic = runtime.export_dynamic;
      }
      namespace hl = link::elf::hosted;
      // A linker script (glibc's libc.so and libm.so) stands for the inputs it lists.
      const auto add = [&](this const auto& self, const std::string& path, bool configured, bool as_needed,
                           int depth) -> bool {
        auto file = read_archive(path, in_cwd(r, path), configured);
        if (!file) {
          bad_input = std::format("cannot read '{}'", path);
          return false;
        }
        if (const auto kind = hl::classify(file->bytes())) {
          hosted->operands.push_back({false, hosted->files.size()});
          hosted->files.push_back({*kind, std::move(*file), as_needed});
          return true;
        }
        auto listed = hl::read_script(file->bytes());
        if (!listed || depth > 4) {
          bad_input = std::format("{}: {}", path, listed ? "linker scripts nest too deeply" : listed.error());
          return false;
        }
        // A script under the sysroot names the sysroot's files by their paths on the target.
        for (const auto& item : *listed) {
          std::string listed_path = item.path;
          if (!sysroot.empty() && path.starts_with(sysroot) && !listed_path.starts_with(sysroot))
            listed_path = (std::filesystem::path(sysroot) / std::filesystem::path(listed_path).relative_path()).native();
          if (!self(listed_path, configured, as_needed || item.as_needed, depth + 1)) return false;
        }
        return true;
      };
      bool ok = !bad_input;
      for (const auto& path : runtime.startup) ok = ok && add(path, true, false, 0);
      for (const auto [kind, index] : opts->operands) {
        if (!ok) break;
        if (kind == Kind::source) hosted->operands.push_back({true, index});
        else ok = add(kind == Kind::object ? opts->objects[index] : opts->archives[index].spec, false, false, 0);
      }
      for (const auto& path : opts->libraries) ok = ok && add(path, false, false, 0);
      if (!opts->nostdlibxx)
        for (const auto& path : runtime.cxx) ok = ok && add(path, true, false, 0);
      for (const auto& path : runtime.system) ok = ok && add(path, true, false, 0);
      for (const auto& path : runtime.finish) ok = ok && add(path, true, false, 0);
    }
    std::vector<pipeline::LinkOperand> final_operands;
    std::vector<std::string> wasi_runtime_undefined;
    if (opts->hosted_wasi) {
      const std::string sysroot = opts->sysroot.empty() ? std::string() : in_cwd(r, opts->sysroot);
      std::vector<std::string> resolved_lib_dirs;
      resolved_lib_dirs.reserve(opts->library_dirs.size());
      for (const std::string& dir : opts->library_dirs) resolved_lib_dirs.push_back(in_cwd(r, dir));
      bool has_explicit_libycxx = false;
      bool has_explicit_libycxx_abi = false;
      bool has_explicit_wasi_crt = false;
      std::vector<std::string> explicit_cxx_dirs;
      for (const auto& entry : opts->archives) {
        if (entry.from_l_flag) {
          const std::string fname = entry.spec.starts_with(':') ? entry.spec.substr(1) : "lib" + entry.spec + ".a";
          if (fname == "libycxx.a") has_explicit_libycxx = true;
          else if (fname == "libycxx-abi.a") has_explicit_libycxx_abi = true;
          else if (fname == "libycxx-wasi-crt.a") has_explicit_wasi_crt = true;
          continue;
        }
        const std::filesystem::path ap(in_cwd(r, entry.spec));
        const std::string fname = ap.filename().generic_string<char>();
        if (fname == "libycxx.a") {
          has_explicit_libycxx = true;
          const std::string dir = ap.parent_path().native();
          if (!dir.empty() && !std::ranges::contains(explicit_cxx_dirs, dir)) explicit_cxx_dirs.push_back(dir);
        } else if (fname == "libycxx-abi.a") {
          has_explicit_libycxx_abi = true;
          const std::string dir = ap.parent_path().native();
          if (!dir.empty() && !std::ranges::contains(explicit_cxx_dirs, dir)) explicit_cxx_dirs.push_back(dir);
        } else if (fname == "libycxx-wasi-crt.a") {
          has_explicit_wasi_crt = true;
        }
      }
      auto found = pipeline::wasi_runtime({
          .is_wasm64 = config.target->architecture == ast::Architecture::wasm64,
          .triple = config.target->triple,
          .multiarch = config.target->multiarch,
          .executable = pp::detail::executable_path().value_or(""),
          .sysroot = sysroot,
          .exec_model = opts->exec_model,
          .nostdlibxx = opts->nostdlibxx,
          .nostartfiles = opts->nostartfiles,
          .nodefaultlibs = opts->nodefaultlibs,
          .has_explicit_libycxx = has_explicit_libycxx,
          .has_explicit_libycxx_abi = has_explicit_libycxx_abi,
          .has_explicit_wasi_crt = has_explicit_wasi_crt,
          .library_dirs = resolved_lib_dirs,
          .explicit_cxx_dirs = explicit_cxx_dirs,
      });
      if (!found) {
        bad_input = found.error();
      } else {
        const auto expected_arch = pipeline::object_target(*config.target);
        for (const std::string& crt_path : found->startup) {
          auto text = read_disk(crt_path);
          if (!text) {
            bad_input = std::format("cannot read '{}'", crt_path);
            break;
          }
          const auto bytes = std::span(reinterpret_cast<const std::uint8_t*>(text->data()), text->size());
          auto o = obj::wasm::read_object(bytes, crt_path);
          if (!o) {
            bad_input = o.error();
            break;
          }
          if (o->arch != expected_arch) {
            bad_input = std::format("{}: object target '{}' does not match '--target={}'", crt_path,
                                    o->arch == obj::target::wasm64 ? "wasm64" : "wasm32", config.target->triple);
            break;
          }
          final_operands.push_back({Kind::object, objects.size()});
          objects.push_back(std::move(*o));
        }
        if (!bad_input && found->synthesize_reactor_init) {
          final_operands.push_back({Kind::object, objects.size()});
          objects.push_back(pipeline::wasm64_reactor_startup());
        }
        // User operands in CLI order.
        const std::filesystem::path own_wasi = [&] {
          const auto exe = pp::detail::executable_path().value_or("");
          return exe.empty() ? std::filesystem::path{}
                             : (std::filesystem::path(exe).parent_path().parent_path() / "lib/ycxx" /
                                config.target->triple);
        }();
        for (const auto [kind, index] : opts->operands) {
          if (bad_input) break;
          if (kind == Kind::source) {
            final_operands.push_back({Kind::source, index});
            continue;
          }
          if (kind == Kind::archive) {
            const auto& entry = opts->archives[index];
            std::string display_path = entry.spec;
            std::string open_path;
            if (entry.from_l_flag) {
              const std::string fname = entry.spec.starts_with(':') ? entry.spec.substr(1) : "lib" + entry.spec + ".a";
              std::error_code ec;
              std::vector<std::filesystem::path> search;
              for (const std::string& dir : resolved_lib_dirs) search.emplace_back(dir);
              if (!sysroot.empty()) {
                if (!config.target->multiarch.empty())
                  search.push_back(std::filesystem::path(sysroot) / "lib" / config.target->multiarch);
                search.push_back(std::filesystem::path(sysroot) / "lib");
              }
              if (!own_wasi.empty() && std::filesystem::is_directory(own_wasi, ec)) search.push_back(own_wasi);
              for (const auto& dir : search) {
                const auto cand = dir / fname;
                if (std::filesystem::is_regular_file(cand, ec)) {
                  display_path = cand.native();
                  open_path = cand.native();
                  break;
                }
              }
              if (open_path.empty()) {
                bad_input = std::format("cannot find '-l{}'", entry.spec);
                break;
              }
            } else {
              open_path = in_cwd(r, entry.spec);
            }
            auto archive = read_archive(display_path, open_path, false);
            if (!archive) {
              bad_input = std::format("cannot read '{}'", display_path);
              break;
            }
            final_operands.push_back({Kind::archive, archives.size()});
            archives.push_back(std::move(*archive));
            continue;
          }
          const auto& path = opts->objects[index];
          auto text = read_disk(in_cwd(r, path));
          if (!text) {
            bad_input = std::format("cannot read '{}'", path);
            break;
          }
          const auto bytes = std::span(reinterpret_cast<const std::uint8_t*>(text->data()), text->size());
          auto o = obj::wasm::read_object(bytes, path);
          if (!o) {
            bad_input = o.error();
            break;
          }
          if (o->arch != expected_arch) {
            bad_input = std::format("{}: object target '{}' does not match '--target={}'", path,
                                    o->arch == obj::target::wasm64 ? "wasm64" : "wasm32", config.target->triple);
            break;
          }
          final_operands.push_back({Kind::object, objects.size()});
          objects.push_back(std::move(*o));
        }
        auto append_runtime_archives = [&](const std::vector<std::string>& paths) {
          for (const std::string& ar_path : paths) {
            if (bad_input) break;
            auto archive = read_archive(ar_path, ar_path, true);
            if (!archive) {
              bad_input = std::format("cannot read '{}'", ar_path);
              break;
            }
            final_operands.push_back({Kind::wasm_runtime_archive, archives.size()});
            archives.push_back(std::move(*archive));
          }
        };
        if (!bad_input) append_runtime_archives(found->cxx);
        if (!bad_input) append_runtime_archives(found->system);
        wasi_runtime_undefined = std::move(found->undefined);
      }
    }
    for (const auto [kind, index] : opts->operands) {
      if (hosted || opts->hosted_wasi) break;
      if (kind == Kind::source) continue;
      const bool configured_runtime = kind == Kind::darwin_runtime_archive;
      const bool archive_input = kind == Kind::archive || configured_runtime;
      if (archive_input) {
        const auto& entry = opts->archives[index];
        std::string display_path = entry.spec;
        std::string open_path;
        if (entry.from_l_flag) {
          const std::string fname = entry.spec.starts_with(':') ? entry.spec.substr(1) : "lib" + entry.spec + ".a";
          std::error_code ec;
          std::vector<std::filesystem::path> search;
          for (const std::string& dir : opts->library_dirs) search.emplace_back(in_cwd(r, dir));
          if (config.target->operating_system == ast::OperatingSystem::wasi && !opts->sysroot.empty()) {
            const std::filesystem::path sr(in_cwd(r, opts->sysroot));
            if (!config.target->multiarch.empty()) search.push_back(sr / "lib" / config.target->multiarch);
            search.push_back(sr / "lib");
          }
          for (const auto& dir : search) {
            const auto cand = dir / fname;
            if (std::filesystem::is_regular_file(cand, ec)) {
              display_path = cand.native();
              open_path = cand.native();
              break;
            }
          }
          if (open_path.empty()) {
            bad_input = std::format("cannot find '-l{}'", entry.spec);
            break;
          }
        } else {
          open_path = in_cwd(r, entry.spec);
        }
        auto archive = read_archive(display_path, open_path, configured_runtime);
        if (!archive) {
          bad_input = configured_runtime
                          ? std::format("cannot read libycxx's runtime '{}': rebuild ycxx, or link without it "
                                        "using '-nostdlib++'", display_path)
                          : std::format("cannot read '{}'", display_path);
          break;
        }
        archives.push_back(std::move(*archive));
        continue;
      }
      const auto& path = opts->objects[index];
      auto text = read_disk(in_cwd(r, path));
      if (!text) {
        bad_input = std::format("cannot read '{}'", path);
        break;
      }
      const auto bytes = std::span(reinterpret_cast<const std::uint8_t*>(text->data()), text->size());
      auto o = config.target->object_format == ast::ObjectFormat::elf
                   ? obj::elf::read_object(bytes, path)
                   : config.target->object_format == ast::ObjectFormat::wasm
                         ? obj::wasm::read_object(bytes, path)
                         : obj::macho::read_object(bytes, path);
      if (!o) {
        bad_input = o.error();
        break;
      }
      if (config.target->is_wasm() && o->arch != pipeline::object_target(*config.target)) {
        bad_input = std::format("{}: object target '{}' does not match '--target={}'", path,
                                o->arch == obj::target::wasm64 ? "wasm64" : "wasm32", config.target->triple);
        break;
      }
      objects.push_back(std::move(*o));
    }
    if (!bad_input && config.target->is_wasm()) {
      for (const std::string& file_path : opts->allow_undefined_files) {
        auto text = read_disk(in_cwd(r, file_path));
        if (!text) {
          bad_input = std::format("cannot read '{}'", file_path);
          break;
        }
        std::string_view sv = *text;
        while (!sv.empty()) {
          const auto nl = sv.find('\n');
          std::string_view line = nl == std::string_view::npos ? sv : sv.substr(0, nl);
          if (const auto hash = line.find('#'); hash != std::string_view::npos) line = line.substr(0, hash);
          while (!line.empty() && (line.front() == ' ' || line.front() == '\t' || line.front() == '\r'))
            line.remove_prefix(1);
          while (!line.empty() && (line.back() == ' ' || line.back() == '\t' || line.back() == '\r'))
            line.remove_suffix(1);
          if (!line.empty()) opts->wasm_link.allow_undefined_symbols.emplace_back(line);
          if (nl == std::string_view::npos) break;
          sv.remove_prefix(nl + 1);
        }
      }
    }
    std::optional<link::elf::dynamic_options> dynamic;
    if (!bad_input && opts->interpreter) {
      dynamic.emplace(link::elf::dynamic_options{*opts->interpreter, {}});
      for (const std::string& path : opts->libraries) {
        auto text = read_disk(in_cwd(r, path));
        if (!text) {
          bad_input = std::format("cannot read '{}'", path);
          break;
        }
        const std::span bytes(reinterpret_cast<const std::uint8_t*>(text->data()), text->size());
        auto library = link::elf::read_shared_object(bytes, path);
        if (!library) {
          bad_input = library.error();
          break;
        }
        dynamic->libraries.push_back(std::move(*library));
      }
    }
    std::vector<pipeline::DarwinDylibInput> darwin_dylibs;
    if (!bad_input) {
      for (const std::string& path : opts->dylibs) {
        auto text = read_disk(in_cwd(r, path));
        if (!text) {
          bad_input = std::format("cannot read '{}'", path);
          break;
        }
        const std::span bytes(reinterpret_cast<const std::uint8_t*>(text->data()), text->size());
        auto library = link::read_dylib(bytes, path);
        if (!library) {
          bad_input = std::move(library.error());
          break;
        }
        darwin_dylibs.push_back({path, std::move(*library), fingerprint128(bytes)});
      }
    }
    std::vector<std::string> archive_undef = std::move(wasi_runtime_undefined);
    for (const std::string& u : opts->undefined) {
      if (!std::ranges::contains(archive_undef, u)) archive_undef.push_back(u);
    }
    if (config.target->is_wasm()) {
      opts->wasm_link.undefined = archive_undef;
      if (!opts->wasm_link.no_entry && !opts->wasm_link.entry.empty())
        archive_undef.push_back(opts->wasm_link.entry);
      if (opts->hosted_wasi && config.target->architecture == ast::Architecture::wasm32 &&
          !opts->wasm_link.no_entry && opts->wasm_link.entry == "_start" && !opts->nostartfiles) {
        archive_undef.emplace_back("__main_argc_argv");
      }
      archive_undef.append_range(opts->wasm_link.exports);
      archive_undef.append_range(opts->wasm_link.export_if_defined);
    }
    std::optional<pipeline::ArchiveLinkInputs> archive_link;
    if ((!archives.empty() || opts->hosted_wasi) && !hosted) {
      archive_link.emplace(pipeline::ArchiveLinkInputs{
          pipeline::object_target(*config.target),
          opts->hosted_wasi ? std::move(final_operands) : std::move(opts->operands),
          std::move(archives), std::move(archive_undef)});
    }
    std::optional<link::wasm::options> wasm_options;
    if (config.target->is_wasm()) wasm_options = std::move(opts->wasm_link);
    if (bad_input) key.until = pipeline::Until::object;
    else key.program = session.program(
        {key.units, std::move(objects), out.filename().native(), std::move(dynamic),
         std::move(archive_link), key.check_policies, std::move(opts->soname), key.optimization,
         std::move(opts->install_name), std::move(darwin_dylibs), std::move(hosted), std::move(wasm_options)});
  }
  const pipeline::Until until = bad_input ? pipeline::Until::link : key.until;
  pipeline::RunStats rs;
  std::optional<WarningTracer> warning_tracer;
  if (tracer) warning_tracer.emplace(*tracer, opts->warnings);
  std::optional<pipeline::Built> built = session.run<pipeline::Build>(
      session.request(std::move(key)), stop, &rs, warning_tracer ? &*warning_tracer : nullptr);
  if (!built) {
    stopped = true;
    return d;
  }
  d.report.restarts = static_cast<std::uint32_t>(rs.restarts);
  d.report.executed = rs.engine.executed;
  d.report.validated = rs.engine.validated;
  count_regions();

  for (std::size_t i = 0; i < opts->sources.size(); ++i) {
    const pipeline::UnitBuilt& u = built->units[i];
    const std::string& path = opts->sources[i];
    Renderer render(d.err, path, *opts, r.color_diagnostics, diagnostics);
    bool has_errors = u.front_failed;
    for (const pipeline::Message& m : u.messages) has_errors |= render.diagnostic(m);
    if (!u.readable || has_errors) {
      failed = true;
      continue;
    }
    if (until == pipeline::Until::syntax) continue;
    for (const pipeline::Message& m : u.errors) render.diagnostic(m);
    if (!u.object) {
      failed = true;
      continue;
    }
    if (until == pipeline::Until::object) {
      Output output;
      output.path = opts->output ? *opts->output : object_name(path).native();
      if (opts->dependencies) {
        auto dep = make_dependencies(r, *opts, output.path, u.dependencies);
        if (!dep) {
          render.file_level(dep.error());
          failed = true;
          continue;
        }
        output.dependency_file = std::move(*dep);
      }
      if (obj::is_elf(u.object->arch)) {
        auto bytes = obj::elf::write_object(*u.object);
        if (!bytes) {
          render.file_level(bytes.error());
          failed = true;
          continue;
        }
        output.bytes = std::move(*bytes);
      } else if (obj::is_wasm(u.object->arch)) {
        auto bytes = obj::wasm::write_object(*u.object);
        if (!bytes) {
          render.file_level(bytes.error());
          failed = true;
          continue;
        }
        output.bytes = std::move(*bytes);
      } else output.bytes = obj::macho::write_object(*u.object);
      d.outputs.push_back(std::move(output));
    }
  }
  if (failed || until != pipeline::Until::link) {
    if (failed) d.exit_status = 1;
    return d;
  }
  if (bad_input) {
    fail(d, *bad_input);
    return d;
  }
  const pipeline::Linked& image = *built->linked;
  if (!image.errors.empty()) {
    for (const std::string& e : image.errors) std::format_to(std::back_inserter(d.err), "ycxx: error: {}\n", e);
    d.exit_status = 1;
    return d;
  }
  d.outputs.push_back({out.native(), image.image, !opts->shared});
  return d;
}

std::optional<pipeline::FileOffset> definition(const Request& r, pp::Host& host, pipeline::Session& session,
                                               const std::string& file, std::uint32_t offset, Units units) {
  auto opts = parse_options(views(r.argv));
  if (!opts || opts->query != Options::Query::none || opts->sources.empty()) return std::nullopt;
  pp::Config config = preprocessing_config(std::move(opts->pp), r);
  config.view = units.view;
  pp::configure(config, host);
  const std::string& s = opts->sources.front();
  const pipeline::TuId tu = session.unit({s, r.cwd, config, object_name(s).native()});
  auto found = session.run<pipeline::DefinitionAt>({tu, pp::path_id(file), offset});
  return found ? *found : std::nullopt;
}

void write_outputs(Done& d) {
  for (const Output& o : d.outputs) {
    auto err = o.dependency_file ? write_object_and_dependencies(o, *o.dependency_file)
                                 : pipeline::write_file(o.path, o.bytes, o.executable);
    if (err) fail(d, *err);
  }
}

int finish(Done& d) {
  write_outputs(d);
  std::cout << d.out << std::flush;
  std::cerr << d.err << std::flush;
  return d.exit_status;
}

}  // namespace ycxx::compile
