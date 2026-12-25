// The c++-compatible request (daemon design §3.2, §7.1): a command line in; stdout, stderr, the
// exit status and the output files out. The daemon and the in-process path run this same handler,
// so `ycxx cxx` behaves the same with or without a daemon. Files are read through a `pp::Host`
// (the daemon's file table, or the disk); the client writes the outputs (`write_outputs`).
module;
#include <errno.h>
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
import ycxx.diagnostics;
import ycxx.engine;
import ycxx.lex;
import ycxx.pp;
import ycxx.ast.target;
import ycxx.hash;
import ycxx.json;
export import :host;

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
  bool json_diagnostics = false;   // never style diagnostics inside JSON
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
int tuning_command(std::span<const std::string_view> args);

std::optional<Done> driver_query(std::span<const std::string> argv, bool terminal, bool json);

// Render a command diagnostic when a compiler session could not start.
Done startup_failure(const Request& request, const pipeline::Message& message);

// Polled while the request runs (every 50 ms or so, on the calling thread); true cancels it, and
// its answer is then meaningless. The daemon also applies batches from it, which restart the
// request where it stopped (daemon design §4.1).
using Stop = std::function<bool()>;

// The variables of `environment` this process has.
std::vector<std::pair<std::string, std::string>> environment_now();
bool diagnostic_terminal();

struct DiagnosticStyle {
  bool plain;
  bool colors;
};
// The compiler's display options, including their command-line operand rules.
DiagnosticStyle diagnostic_style(std::span<const std::string> argv);

// The worker pool a session runs on (daemon design §8.2), the same in-process and in the daemon:
// `YCXX_THREADS` workers (default: the hardware's concurrency) and the chaos seed
// `YCXX_CHAOS_SEED`, which perturbs the schedule for tests. Outputs do not depend on either
// (DECISIONS §4).
struct Threads {
  unsigned count = 1;
  std::optional<std::uint64_t> chaos_seed;
  std::vector<pipeline::Message> warnings;
};
Threads threads();
// With a request, honor its diagnostic options. Daemon startup logs use plain terminal text.
std::string render_worker_warnings(const Threads& t, const Request* request = nullptr);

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

// True for a path that names a translation-unit root without an explicit language option.
bool is_source_path(std::string_view path);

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
// preprocessing options, language modes and warning controls, as for `check_one`. Returns nothing
// when the listed input has no supported source language.
std::optional<Request> check_command(std::span<const std::string> args, std::string cwd, std::string_view source,
                                     std::vector<std::pair<std::string, std::string>> env);

// Splits a response file's text into arguments: whitespace separates them, and quotes and
// backslashes escape as in a shell's words.
std::vector<std::string> split_words(std::string_view text);

struct PublicationFailure {
  std::string errors;
  std::uint64_t duration_ns;
};

// Writes the requested files, adding failures to the reply and returning their trace details.
std::optional<PublicationFailure> write_outputs(Done& d, const Request& r);

// Prints the finished reply's stdout and stderr and returns its exit status.
int finish(const Done& d);

// Go-to-definition (#170): in the unit of `r`'s first source, the place where the entity named at
// byte `offset` of `file` (absolute: the source or a header it includes) is first declared.
std::optional<pipeline::FileOffset> definition(const Request& r, pp::Host& host, pipeline::Session& session,
                                               const std::string& file, std::uint32_t offset, Units units = {});

}  // namespace ycxx::compile

namespace ycxx::compile {
namespace {

// Extension warnings participate in `pedantic` only where their profile behavior is modeled.
enum class WarningFlag : std::uint8_t {
  all, extra, multichar, attributes, sized_deallocation, constant_conversion, enum_too_large, pointer_type_mismatch,
  bit_field_width, overflow, literal_range, unused_variable, unused_label, global_module, pedantic, deprecated, count
};

struct WarningSelection {
  WarningFlag flag;
  bool enabled;
  bool as_error;
};

std::optional<WarningSelection> warning_option(std::string_view arg) {
  if (arg == "-pedantic") arg = "-Wpedantic";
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
      {"pointer-type-mismatch", WarningFlag::pointer_type_mismatch},
      {"bitfield-width", WarningFlag::bit_field_width},
      {"overflow", WarningFlag::overflow},
      {"literal-range", WarningFlag::literal_range},
      {"unused-variable", WarningFlag::unused_variable}, {"unused-label", WarningFlag::unused_label},
      {"global-module", WarningFlag::global_module},
      {"pedantic", WarningFlag::pedantic},
      {"deprecated", WarningFlag::deprecated}};
  for (const auto& [name, flag] : names)
    if (arg == name && (!as_error || flag == WarningFlag::enum_too_large || flag == WarningFlag::overflow ||
                        flag == WarningFlag::literal_range || flag == WarningFlag::bit_field_width ||
                        flag == WarningFlag::unused_variable || flag == WarningFlag::unused_label ||
                        flag == WarningFlag::global_module || flag == WarningFlag::pedantic ||
                        flag == WarningFlag::deprecated || flag == WarningFlag::pointer_type_mismatch))
      return WarningSelection{flag, enabled, as_error};
  return std::nullopt;
}

// Warning flags affect presentation only. Requests with different selections can reuse the
// same preprocessing and semantic results.
class WarningOptions {
 public:
  void select(WarningSelection selection) {
    const auto index = std::to_underlying(selection.flag);
    const bool pedantic = selection.flag == WarningFlag::pedantic;
    if (selection.as_error) {
      errors_[index] = selection.enabled;
      if (pedantic) gcc_pedantic_error_ = selection.enabled;
    }
    if (!selection.as_error || selection.enabled) {
      flags_[index] = selection.enabled;
      if (pedantic) gcc_pedantic_enabled_ = selection.enabled;
    }
  }
  void compatibility(ast::Compatibility mode) { compatibility_ = mode; }
  void suppress_warnings() { suppress_warnings_ = true; }
  void warnings_as_errors(bool enabled) { warnings_as_errors_ = enabled; }
  void pedantic_errors() {
    pedantic_errors_ = true;
    // GCC's strict flag overrides an earlier group suppression or demotion.
    // Clang honors an explicit suppression or demotion in either order.
    gcc_pedantic_enabled_ = true;
    gcc_pedantic_error_ = true;
  }

  bool is_error(bool error, lex::Warning warning) const {
    if (error) return true;
    const auto promoted = [&](WarningFlag flag, bool forced = false) {
      return errors_[std::to_underlying(flag)].value_or(forced || warnings_as_errors_);
    };
    switch (warning) {
      case lex::Warning::enum_too_large: return promoted(WarningFlag::enum_too_large, pedantic_errors_);
      case lex::Warning::pointer_type_mismatch: return promoted(WarningFlag::pointer_type_mismatch, pedantic_errors_);
      case lex::Warning::bit_field_width: return promoted(WarningFlag::bit_field_width);
      case lex::Warning::overflow: return promoted(WarningFlag::overflow);
      case lex::Warning::literal_range: return promoted(WarningFlag::literal_range);
      case lex::Warning::unused_variable: return promoted(WarningFlag::unused_variable);
      case lex::Warning::unused_label: return promoted(WarningFlag::unused_label);
      case lex::Warning::global_module: return promoted(WarningFlag::global_module);
      case lex::Warning::c_macro_name_spacing: return pedantic_errors_ || warnings_as_errors_;
      case lex::Warning::pedantic:
        return compatibility_ == ast::Compatibility::gcc ? gcc_pedantic_error_.value_or(warnings_as_errors_)
                                                        : promoted(WarningFlag::pedantic, pedantic_errors_);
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
        return selected(WarningFlag::multichar).value_or(compatibility_ == ast::Compatibility::gcc ||
                                                       selected(WarningFlag::all).value_or(true));
      case lex::Warning::attributes: return selected(WarningFlag::attributes).value_or(true);
      case lex::Warning::sized_deallocation:
        return selected(WarningFlag::sized_deallocation).value_or(selected(WarningFlag::extra).value_or(false));
      case lex::Warning::constant_conversion: return selected(WarningFlag::constant_conversion).value_or(true);
      case lex::Warning::pointer_type_mismatch: return selected(WarningFlag::pointer_type_mismatch).value_or(true);
      case lex::Warning::enum_too_large: return selected(WarningFlag::enum_too_large).value_or(true);
      case lex::Warning::bit_field_width: return selected(WarningFlag::bit_field_width).value_or(true);
      case lex::Warning::overflow: return selected(WarningFlag::overflow).value_or(true);
      case lex::Warning::literal_range: return selected(WarningFlag::literal_range).value_or(true);
      case lex::Warning::unused_variable:
        return selected(WarningFlag::unused_variable).value_or(selected(WarningFlag::all).value_or(false));
      case lex::Warning::unused_label:
        return selected(WarningFlag::unused_label).value_or(selected(WarningFlag::all).value_or(false));
      case lex::Warning::global_module: return selected(WarningFlag::global_module).value_or(true);
      case lex::Warning::c_macro_name_spacing: return true;
      case lex::Warning::pedantic:
        return compatibility_ == ast::Compatibility::gcc ? gcc_pedantic_enabled_
            : selected(WarningFlag::pedantic).value_or(pedantic_errors_);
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
  ast::Compatibility compatibility_ = ast::Compatibility::spec;
  std::optional<bool> gcc_pedantic_error_;
  bool suppress_warnings_ = false;
  bool warnings_as_errors_ = false;
  bool pedantic_errors_ = false;
  bool gcc_pedantic_enabled_ = false;
};

class WarningTracer final : public engine::Tracer {
 public:
  WarningTracer(engine::Tracer& next, const WarningOptions& warnings, std::optional<engine::TraceEvent> tuning)
      : next_(next), warnings_(warnings), tuning_(std::move(tuning)) {}

  void event(engine::TraceEvent e) noexcept override {
    if (e.kind == engine::kind_name<pipeline::Build>() && e.parent == 0 && tuning_) {
      auto input = std::move(*tuning_);
      tuning_.reset();
      input.parent = e.id;
      input.start = input.end = e.start;
      next_.event(std::move(input));
    }
    next_.event(std::move(e));
  }
  bool values() const noexcept override { return next_.values(); }
  bool starts() const noexcept override { return next_.starts(); }
  void started(engine::TraceEvent e) noexcept override { next_.started(std::move(e)); }
  bool promotes_warning(std::uint32_t category) const noexcept override {
    const auto warning = static_cast<lex::Warning>(category);
    return warnings_.emits(false, warning) && warnings_.is_error(false, warning);
  }
  bool shows_warning(std::uint32_t category) const noexcept override {
    const auto warning = static_cast<lex::Warning>(category);
    return warnings_.emits(false, warning) && !warnings_.is_error(false, warning);
  }

 private:
  engine::Tracer& next_;
  const WarningOptions& warnings_;
  std::optional<engine::TraceEvent> tuning_;
};

struct SourceInput {
  std::string path;  // as written on the command line
  lex::SourceStandard standard;
  std::string_view foreign_standard = {};
  bool foreign_standard_is_error = false;

  // The object a `-c` without `-o` writes.
  std::filesystem::path object_name() const {
    return std::filesystem::path(path).filename().replace_extension(".o");
  }
};

// What the c++-compatible command line asks for.
struct Options {
  enum class Stop { link, object, syntax, preprocess, interface } stop = Stop::link;
  enum class Query { none, include, machine, targets } query = Query::none;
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
  std::string sdk;             // `--sdk=<path>`, portable vendor SDK bundle directory (#3681)
  bool check_policies = false;
  pipeline::OptimizationMode optimization = pipeline::OptimizationMode::none;
  std::optional<std::string> tuning_profile;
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
  std::vector<SourceInput> sources;  // translation units
  std::vector<pipeline::ModuleArtifactInput> module_artifacts;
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
  if (arg == "--print-targets" || arg == "-print-targets") return Options::Query::targets;
  return Options::Query::none;
}

std::optional<lex::SourceStandard> source_standard_for_path(std::string_view f) {
  if (f.ends_with(".c")) return lex::SourceStandard::c23;
  for (std::string_view ext : {".cpp", ".cc", ".cxx", ".c++", ".C", ".cppm", ".ixx"})
    if (f.ends_with(ext)) return lex::SourceStandard::cxx26;
  return std::nullopt;
}

std::string_view language_option(lex::SourceStandard standard) {
  return standard == lex::SourceStandard::c23 ? "c" : "c++";
}

std::optional<lex::SourceStandard> source_standard_for_language(std::string_view language) {
  if (language == "c") return lex::SourceStandard::c23;
  if (language == "c++") return lex::SourceStandard::cxx26;
  return std::nullopt;
}

std::optional<lex::SourceStandard> source_standard_for_option(std::string_view option) {
  if (option == "-std=c23" || option == "-std=c2x") return lex::SourceStandard::c23;
  if (option == "-std=c++26" || option == "-std=c++2c") return lex::SourceStandard::cxx26;
  return std::nullopt;
}

bool is_shared_object(std::string_view f) {
  const auto slash = f.rfind('/');
  if (slash != std::string_view::npos) f.remove_prefix(slash + 1);
  return f.ends_with(".so") || f.contains(".so.");
}

struct InvocationProblem {
  pipeline::Message message;
  Options::Query query;
  bool plain;
  std::optional<bool> colors;
};

// Parses the arguments, or says why it cannot.
std::expected<Options, InvocationProblem> parse_options(std::span<const std::string_view> args, bool validate_invocation = true) {
  Options o;
  o.pp.target = pp::native_target;
  std::vector<std::string_view> other_inputs;
  std::optional<lex::SourceStandard> override_standard;
  std::string_view c_standard_option, cxx_standard_option, last_standard_option;
  std::string_view clang_bit_field_warning;
  bool has_explicit_entry = false;
  std::string pending_wl_flag;
  const auto bad = [&](std::string text, std::string help = {}, std::string_view code = "driver.invalid_invocation") {
    return std::unexpected(InvocationProblem{
        {.offset = std::nullopt, .text = std::move(text), .where = "ycxx", .code = std::string(code), .help = std::move(help)},
        o.query, o.plain_diagnostics, o.color_diagnostics});
  };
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
  const auto parse_argument = [&](std::size_t& i) -> std::expected<void, InvocationProblem> {
    std::string_view a = args[i];
    auto pp_option = pp::take_option(args, i, o.pp);
    if (!pp_option) return bad(std::move(pp_option.error()), {}, "driver.preprocessor_option");
    if (*pp_option) return {};
    // This spelling explicitly selects the existing automatic-variable initialization behavior.
    if (a == "-ftrivial-auto-var-init=uninitialized") return {};
    if (auto query = query_option(a); query != Options::Query::none) {
      if (o.query != Options::Query::targets && o.query != Options::Query::machine) o.query = query;
      else if (query == Options::Query::targets) o.query = query;
    } else if (a == "-c") o.stop = Options::Stop::object;
    else if (a == "-fsyntax-only") o.stop = Options::Stop::syntax;
    else if (a == "--precompile") o.stop = Options::Stop::interface;
    else if (a.starts_with("-fmodule-file=")) {
      const auto specification = a.substr(std::string_view("-fmodule-file=").size());
      const auto separator = specification.find('=');
      if (separator == 0 || separator == std::string_view::npos || separator + 1 == specification.size())
        return bad("'-fmodule-file' requires a module name and path", "use '-fmodule-file=NAME=PATH'",
                   "driver.module_file");
      o.module_artifacts.push_back({std::string(specification.substr(0, separator)),
                                    std::string(specification.substr(separator + 1))});
    } else if (a == "-fcheck-policies") o.check_policies = true;
    else if (a == "-O0") o.optimization = pipeline::OptimizationMode::none;
    else if (a == "-fycxx-optimize=heuristic") o.optimization = pipeline::OptimizationMode::heuristic;
    else if (a == "-fycxx-optimize=solver") o.optimization = pipeline::OptimizationMode::solver;
    else if (a.starts_with("-fycxx-tuning=")) {
      const auto path = a.substr(std::string_view("-fycxx-tuning=").size());
      if (path.empty() || o.tuning_profile)
        return bad("'-fycxx-tuning' requires one profile path", "pass '-fycxx-tuning=path' once", "driver.tuning_profile");
      o.tuning_profile = path;
    } else if (a == "-E") o.stop = Options::Stop::preprocess;
    else if (a == "-MD") o.dependencies = true;
    else if (a.starts_with("-MF") || a.starts_with("-MT")) {
      const auto option = a.substr(0, 3);
      const auto operand = option == "-MF" ? "supply a dependency file path after '-MF'" : "supply a make target after '-MT'";
      if (a == option && i + 1 == args.size())
        return bad(std::format("argument to '{}' is missing", option), operand, "driver.missing_argument");
      const auto value = a == option ? args[++i] : a.substr(option.size());
      if (value.empty()) return bad(std::format("argument to '{}' is empty", option), operand, "driver.invalid_argument");
      if (option == "-MF") o.dependency_path = value;
      else o.dependency_targets.emplace_back(value);
    } else if (a == "-nostdlib") o.nostdlib = true;
    else if (a == "-nostdlib++") o.nostdlibxx = true;
    else if (a == "-nostartfiles") o.nostartfiles = true;
    else if (a == "-nodefaultlibs") o.nodefaultlibs = true;
    else if (a == "-shared") o.shared = true;
    else if (a == "-dynamiclib") o.dynamiclib = true;
    else if (a == "-Wl,-soname" || a == "-Wl,--soname")
      return bad("a SONAME is required after '-Wl,-soname,'");
    else if (a.starts_with("-Wl,-soname,") || a.starts_with("-Wl,--soname,")) {
      if (o.soname) return bad("duplicate SONAME option");
      const std::string_view prefix = a.starts_with("-Wl,-soname,") ? "-Wl,-soname," : "-Wl,--soname,";
      const auto name = a.substr(prefix.size());
      if (name.contains(',')) return bad("the SONAME option takes one name");
      o.soname = name;
    } else if (a == "-Wl,-install_name") {
      return bad("an install name is required after '-Wl,-install_name,'");
    } else if (a.starts_with("-Wl,-install_name,")) {
      if (o.install_name) return bad("duplicate install-name option");
      constexpr std::string_view prefix = "-Wl,-install_name,";
      const auto name = a.substr(prefix.size());
      if (name.contains(',')) return bad("the install-name option takes one name");
      o.install_name = name;
    } else if (a == "-Wl," || a.starts_with("-Wl,")) {
      std::string_view rest = a.substr(4);
      if (rest.empty()) return bad("argument to '-Wl,' is empty");
      std::vector<std::string_view> tokens;
      while (true) {
        const auto comma = rest.find(',');
        const std::string_view part = comma == std::string_view::npos ? rest : rest.substr(0, comma);
        if (part.empty()) return bad(std::format("empty linker argument in '{}'", a));
        tokens.push_back(part);
        if (comma == std::string_view::npos) break;
        rest.remove_prefix(comma + 1);
      }
      for (std::size_t ti = 0; ti < tokens.size(); ++ti) {
        if (!pending_wl_flag.empty()) {
          const std::string flag = std::exchange(pending_wl_flag, {});
          if (auto r = apply_wasm_value_flag(flag, tokens[ti]); !r) return bad(r.error());
          continue;
        }
        auto handled = take_wasm_linker_token(
            tokens[ti], true, [&](std::string_view flag) -> std::expected<std::optional<std::string_view>, std::string> {
              if (ti + 1 < tokens.size()) return std::optional<std::string_view>(tokens[++ti]);
              pending_wl_flag = std::string(flag);
              return std::optional<std::string_view>(std::nullopt);
            });
        if (!handled) return bad(handled.error());
        if (!*handled) return bad(std::format("unsupported linker option '{}'", tokens[ti]));
      }
    } else if (a.starts_with("-mexec-model=")) {
      const std::string_view model = a.substr(13);
      if (model != "command" && model != "reactor")
        return bad(std::format("invalid value '{}' in '-mexec-model='", model));
      o.exec_model = std::string(model);
    } else if (a == "--dynamic-linker" || a.starts_with("--dynamic-linker=")) {
      if (a == "--dynamic-linker" && (i + 1 == args.size() || args[i + 1].starts_with('-')))
        return bad("argument to '--dynamic-linker' is missing", "supply the absolute path to the target's dynamic loader",
                   "driver.missing_argument");
      if (o.interpreter) return bad("duplicate '--dynamic-linker' option");
      constexpr std::string_view prefix = "--dynamic-linker=";
      o.interpreter = a == "--dynamic-linker" ? args[++i] : a.substr(prefix.size());
    } else if (a == "--target" || a.starts_with("--target=")) {
      if (a == "--target" && i + 1 == args.size())
        return bad("argument to '--target' is missing", "supply a target triple after '--target'", "driver.missing_argument");
      auto triple = a == "--target" ? args[++i] : a.substr(9);
      auto parsed = ast::parse_target(triple);
      if (!parsed) {
        const std::string_view code = parsed.error().kind == ast::TargetParseErrorKind::unknown_target
                                          ? "driver.unsupported_target"
                                          : "driver.invalid_argument";
        return bad(std::move(parsed.error().message), std::move(parsed.error().help), code);
      }
      o.pp.target = parsed->target;
      o.pp.target_env = parsed->environment;
      o.pp.target_version = parsed->version;
      o.deprecated_target_triple = parsed->deprecated_triple ? std::string(triple) : std::string{};
    } else if (a == "--sdk" || a.starts_with("--sdk=")) {
      if (a == "--sdk" && i + 1 == args.size())
        return bad("argument to '--sdk' is missing", "supply an SDK bundle directory after '--sdk'",
                   "driver.missing_argument");
      if (!o.sdk.empty()) return bad("duplicate '--sdk' option", "pass '--sdk=<path>' once", "driver.invalid_argument");
      const auto val = a == "--sdk" ? args[++i] : a.substr(6);
      if (val.empty())
        return bad("argument to '--sdk' is empty", "supply an SDK bundle directory after '--sdk='",
                   "driver.invalid_argument");
      o.sdk = std::string(val);
    } else if (a == "-o") {
      if (i + 1 == args.size()) return bad("argument to '-o' is missing", "supply the output file path after '-o'",
                                            "driver.missing_argument");
      o.output = std::string(args[++i]);
    } else if (a.starts_with("-o")) o.output = std::string(a.substr(2));
    else if (a.starts_with("-ftemplate-depth=")) {
      // The limit on nested template instantiations ([temp.inst]/16), as Clang and GCC spell it.
      std::uint32_t n = 0;
      auto v = a.substr(17);
      auto [p, ec] = std::from_chars(v.data(), v.data() + v.size(), n);
      if (ec != std::errc{} || p != v.data() + v.size() || n == 0)
        return bad(std::format("invalid value in '{}'", a), "give a positive integer, for example '-ftemplate-depth=1024'",
                   "driver.invalid_argument");
      o.pp.template_depth = n;
    } else if (a.starts_with("-fclass-call-abi=")) {
      // Which classes pass in registers (DECISIONS §1.6): `itanium`, as upstream Clang and GCC,
      // or `apple`, as Apple Clang on arm64 Darwin.
      auto v = a.substr(17);
      if (v == "itanium") o.pp.call_triviality = ast::CallTriviality::itanium;
      else if (v == "apple") o.pp.call_triviality = ast::CallTriviality::apple;
      else return bad(std::format("invalid value in '{}'", a), "use '-fclass-call-abi=itanium' or '-fclass-call-abi=apple'",
                      "driver.invalid_argument");
    } else if (a.starts_with("-x")) {
      constexpr std::string_view help = "use '-x c', '-x c++' or '-x none'";
      if (a == "-x" && (i + 1 == args.size() || args[i + 1].starts_with('-')))
        return bad("argument to '-x' is missing", std::string(help), "driver.missing_argument");
      const auto language = a == "-x" ? args[++i] : a.substr(2);
      if (language == "none") override_standard.reset();
      else if (const auto mode = source_standard_for_language(language)) override_standard = mode;
      else return bad(std::format("unsupported source language '{}'", language), std::string(help), "driver.unsupported_language");
    } else if (a.starts_with("-std=")) {
      const auto standard = source_standard_for_option(a);
      if (!standard) return bad(std::format("unsupported language standard '{}'", a.substr(5)),
                                "use '-std=c23' for C or '-std=c++26' for C++", "driver.unsupported_standard");
      (standard == lex::SourceStandard::c23 ? c_standard_option : cxx_standard_option) = a;
      last_standard_option = a;
    }
    // Reflection and contracts are part of C++26.
    else if (a == "-pedantic-errors") o.warnings.pedantic_errors();
    else if (a == "-w") o.warnings.suppress_warnings();
    else if (a == "-Werror" || a == "-Wno-error") o.warnings.warnings_as_errors(a == "-Werror");
    else if (a == "-freflection" || a == "-fcontracts") return {};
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
      if (!handled) return bad(handled.error());
    }
    else if (a.starts_with("-") && a != "-")
      return bad(std::format("unsupported option '{}'", a),
                 a == "-fcheck-policy" ? "use '-fcheck-policies' to enable YCXX policy checks" : "",
                 "driver.unsupported_option");
    else if (const auto standard = override_standard.or_else([&] { return source_standard_for_path(a); })) {
      if (a == "-")
        return bad("standard input is not supported as a source operand", {}, "driver.unsupported_input");
      o.operands.push_back({Kind::source, o.sources.size()});
      o.sources.push_back({std::string(a), *standard});
    } else if (a.ends_with(".o")) add_operand(Kind::object, o.objects, a);
    else if (a.ends_with(".a")) add_archive(a, false);
    else other_inputs.push_back(a);
    return {};
  };
  // Preserve the first failure, while honoring presentation flags anywhere in the invocation.
  // Parse their operands through the same path so a file name cannot act as a color switch.
  std::optional<InvocationProblem> problem;
  for (std::size_t i = 0; i < args.size(); ++i) {
    if (auto parsed = parse_argument(i); !parsed && !problem) problem = std::move(parsed.error());
  }
  if (problem) {
    problem->query = o.query;
    problem->plain = o.plain_diagnostics;
    problem->colors = o.color_diagnostics;
    return std::unexpected(std::move(*problem));
  }
  if (!pending_wl_flag.empty())
    return bad(std::format("argument to '{}' is missing", pending_wl_flag));
  if (!o.exec_model.empty() && !has_explicit_entry) {
    o.wasm_link.entry = o.exec_model == "reactor" ? "_initialize" : "_start";
    o.wasm_link.no_entry = false;
  }
  if (!validate_invocation) return o;
  if (o.pp.compatibility != ast::Compatibility::clang && std::ranges::contains(o.pp.embed_dirs, std::string{}))
    return bad("'--embed-dir=' requires a directory", "use '--embed-dir=.' to search the working directory",
               "driver.preprocessor_option");
  if (o.pp.compatibility == ast::Compatibility::gcc && !clang_bit_field_warning.empty())
    return bad(std::format("unsupported option '{}'", clang_bit_field_warning));
  o.warnings.compatibility(o.pp.compatibility);
  if (o.query == Options::Query::targets) return o;
  if (!o.pp.target)
    return bad(std::format("no default target for this build. Use '--target=<triple>' (supported: {})",
                           ast::format_supported_targets()));
  if ((o.has_wasm_link_options || !o.exec_model.empty()) && !o.pp.target->is_wasm())
    return bad("WebAssembly linker options require a WebAssembly target");
  if (o.has_library_search && !o.pp.target->is_wasm())
    return bad("'-L'/'-l' library search is only supported for WebAssembly targets");
  if (o.query != Options::Query::none) return o;
  if (o.pp.compatibility == ast::Compatibility::spec) {
    for (const auto option : {c_standard_option, cxx_standard_option}) {
      if (option.empty() || o.sources.empty()) continue;
      const auto standard = *source_standard_for_option(option);
      if (!std::ranges::contains(o.sources, standard, &SourceInput::standard))
        return bad(std::format("'{}' matches no {} source in this request", option, language_option(standard)),
                   {}, "driver.language_standard_mismatch");
    }
  } else {
    for (auto& source : o.sources) {
      const auto foreign = source.standard == lex::SourceStandard::c23 ? cxx_standard_option : c_standard_option;
      if (o.pp.compatibility == ast::Compatibility::gcc) source.foreign_standard = foreign;
      else if (!foreign.empty() && foreign == last_standard_option) {
        source.foreign_standard = foreign;
        source.foreign_standard_is_error = true;
      }
    }
  }
  if (!o.pp.target->code_generation && (o.stop == Options::Stop::link || o.stop == Options::Stop::object))
    return bad(std::format("code generation for '{}' is not implemented yet (#1991); use '-fsyntax-only' or '-E', "
                                       "or '--target=x86_64-pc-linux-gnu'", o.pp.target->triple));
  const bool linux_link = o.pp.target == &ast::x86_64_linux && o.stop == Options::Stop::link;
  const bool darwin_link = o.pp.target == &ast::aarch64_darwin && o.stop == Options::Stop::link;
  const bool aarch64_linux_link = o.pp.target == &ast::aarch64_linux && o.stop == Options::Stop::link;
  const bool wasm_link = o.pp.target->is_wasm() && o.stop == Options::Stop::link;
  o.hosted_wasi = wasm_link && o.pp.target->operating_system == ast::OperatingSystem::wasi && !o.nostdlib;
  o.sysroot = o.pp.sysroot;
  const auto bad_target_mode = [&](std::string text, std::string help) {
    auto error = bad(std::move(text), std::move(help), "driver.unsupported_target_mode");
    error.error().message.notes.push_back({std::format("this invocation targets '{}'", o.pp.target->triple)});
    return error;
  };
  if (o.dynamiclib && !darwin_link)
    return bad_target_mode("'-dynamiclib' requires an arm64 Darwin link",
                           "use an arm64 Darwin link or remove '-dynamiclib' for this invocation");
  o.shared = o.shared || o.dynamiclib;
  if (o.shared && !linux_link && !aarch64_linux_link && !darwin_link)
    return bad_target_mode("'-shared' requires a Linux or arm64 Darwin link",
                           "select a supported link target and compile without '-c', '-fsyntax-only' or '-E'");
  if (o.soname && !o.shared) return bad("the SONAME option requires '-shared'");
  if (o.soname && !linux_link && !aarch64_linux_link) return bad("the SONAME option requires Linux shared output");
  const bool darwin_shared = darwin_link && o.shared;
  if (o.install_name && !darwin_shared)
    return bad("the install-name option requires arm64 Darwin shared output");
  if (o.interpreter && ((!linux_link && !aarch64_linux_link) || o.shared))
    return bad_target_mode("'--dynamic-linker' requires a Linux executable link",
                           "use '--dynamic-linker' when linking a Linux executable or omit it for this invocation");
  for (std::string_view path : other_inputs) {
    if (darwin_link && !o.shared && path.ends_with(".dylib")) o.dylibs.emplace_back(path);
    else if (is_shared_object(path) || o.interpreter || (o.shared && path.ends_with(".dylib")))
      o.libraries.emplace_back(path);
    else if (path.ends_with(".dylib"))
      return bad("Mach-O dylib inputs require an arm64 Darwin executable link");
    else return bad(std::format("'{}': unknown kind of input file", path));
  }
  if (o.shared) {
    const auto library_option = o.dynamiclib ? "-dynamiclib" : "-shared";
    if (!o.archives.empty() || !o.libraries.empty())
      return bad(std::format("'{}' does not support archive or shared object inputs", library_option));
    if (!o.nostdlib)
      return bad(std::format("'{}' requires '-nostdlib'", library_option), "add '-nostdlib' when linking a shared library with ycxx",
                 "driver.invalid_link_options");
    if (!o.sources.empty() && o.pp.pic == 0)
      return bad(std::format("'{}' source compilation requires '-fPIC' or '-fpic'", library_option),
                 "compile the sources as position-independent code by adding '-fPIC'", "driver.invalid_link_options");
    if (o.check_policies) return bad(std::format("'{}' does not support '-fcheck-policies'", library_option));
    auto& name = darwin_shared ? o.install_name : o.soname;
    if (!name) name = std::filesystem::path(o.output.value_or("a.out")).filename().native();
    if (name->empty() || name->contains('\0') || (!darwin_shared && name->contains('/')))
      return bad(darwin_shared ? "invalid Mach-O dylib install name" : "invalid ELF shared object SONAME");
  }
  const bool linux_ycxx = o.pp.effective_target_env() == ast::TargetEnvironment::ycxx;
  // Without '-nostdlib', a Linux glibc executable links the target C runtime (#390, #1991).
  // `*-linux-ycxx` links as a self-contained static zero-libc ELF executable (#3678).
  o.hosted_linux = (linux_link || aarch64_linux_link) && !o.nostdlib && !o.shared && !linux_ycxx;
  if (o.pp.openmp && (o.stop == Options::Stop::object || o.stop == Options::Stop::link) &&
      o.pp.target != &ast::x86_64_linux)
    return bad_target_mode("native experimental OpenMP requires x86-64 Linux",
                           "select '--target=x86_64-pc-linux-gnu' or use '-fsyntax-only'");
  if (o.pp.openmp && o.stop == Options::Stop::link && !o.hosted_linux)
    return bad("experimental OpenMP requires a hosted executable link");
  if (o.hosted_linux && linux_link && !o.sysroot.empty())
    return bad("'--sysroot' is not supported for hosted x86-64 Linux links yet; their C runtime is the one "
                           "ycxx was built with");
  if (o.hosted_linux && o.interpreter)
    return bad("'--dynamic-linker' requires '-nostdlib'; a hosted Linux link uses the target loader");
  if (!o.archives.empty()) {
    if (!linux_link && !darwin_link && !aarch64_linux_link && !wasm_link)
      return bad("archive inputs require an executable link");
    if (!o.hosted_linux && (o.interpreter || !o.libraries.empty()))
      return bad("archive inputs cannot be combined with explicit Linux dynamic linking");
    if (o.sources.empty() && o.objects.empty()) {
      const bool wasm_archive_only_ok =
          wasm_link && (!o.undefined.empty() || !o.wasm_link.exports.empty() ||
                        !o.wasm_link.export_if_defined.empty() || !o.wasm_link.no_entry);
      if (!wasm_archive_only_ok)
        return bad("an archive link requires at least one source or ordinary object");
    }
  }
  if (!o.libraries.empty() && !linux_link && !aarch64_linux_link)
    return bad("shared object inputs require a Linux executable link");
  if (!o.hosted_linux && (o.interpreter || !o.libraries.empty())) {
    if (!o.nostdlib) return bad("explicit Linux dynamic linking requires '-nostdlib'");
    if (!o.interpreter || !o.interpreter->starts_with('/') || o.interpreter->contains('\0'))
      return bad("Linux dynamic linking requires an absolute '--dynamic-linker' path");
    if (o.libraries.empty()) return bad("Linux dynamic linking requires an explicit shared object");
  }
  if (o.pp.target->object_format != ast::ObjectFormat::elf &&
      o.pp.target->object_format != ast::ObjectFormat::wasm && !darwin_shared && o.nostdlib)
    return bad("unsupported option '-nostdlib'");
  if (!o.pp.target->is_wasm() && o.nostartfiles) return bad("unsupported option '-nostartfiles'");
  if (!o.pp.target->is_wasm() && o.nodefaultlibs) return bad("unsupported option '-nodefaultlibs'");
  if (o.pp.call_triviality == ast::CallTriviality::apple && !o.pp.target->apple_calls)
    return bad_target_mode("invalid value in '-fclass-call-abi=apple'",
                           "use '-fclass-call-abi=itanium' for this target or select arm64 Darwin");
  if (o.sources.empty() && o.objects.empty() && !(wasm_link && !o.archives.empty()))
    return bad("no input files");
  // Only source operands establish a known C-only link. A prebuilt input
  // can depend on the C++ runtime even if every source is C.
  const bool prebuilt_inputs = !o.objects.empty() || !o.archives.empty() || !o.libraries.empty() || !o.dylibs.empty();
  if (o.stop == Options::Stop::link && !prebuilt_inputs && !o.sources.empty() &&
      std::ranges::all_of(o.sources, [](const SourceInput& source) {
        return lex::source_language(source.standard) == lex::SourceLanguage::c;
      }))
    o.nostdlibxx = true;
  // An executable for arm64 macOS links libycxx's runtime after the operands (#842).
  if (darwin_link && !darwin_shared && !o.nostdlibxx) {
    for (const auto& archive : pipeline::darwin_runtime().archives)
      add_archive(archive, false, Kind::darwin_runtime_archive);
    o.undefined = pipeline::darwin_runtime().undefined;
  }
  if (o.output && o.stop == Options::Stop::object && o.sources.size() > 1)
    return bad("cannot specify '-o' with '-c' and several input files");
  if (o.stop == Options::Stop::interface) {
    if (o.sources.size() != 1 || !o.objects.empty() || !o.archives.empty())
      return bad("'--precompile' requires one module interface source file");
    if (lex::source_language(o.sources.front().standard) != lex::SourceLanguage::cxx)
      return bad("'--precompile' requires a C++ module interface source file");
  }
  if (!o.dependencies && (o.dependency_path || !o.dependency_targets.empty())) {
    const auto text = o.dependency_path && !o.dependency_targets.empty() ? "'-MF' and '-MT' require '-MD'"
        : o.dependency_path ? "'-MF' requires '-MD'" : "'-MT' requires '-MD'";
    return bad(text, "generate dependencies by compiling one source with '-c -MD', or remove the dependency-file options",
               "driver.dependency_options");
  }
  if (o.dependencies && (o.stop != Options::Stop::object || o.sources.empty()))
    return bad("'-MD' requires an object-producing '-c' invocation",
               "compile a source with '-c' to generate dependencies, or remove the dependency-file options",
               "driver.dependency_options");
  if (o.dependency_path && o.sources.size() > 1)
    return bad("cannot specify '-MF' with several input files");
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
  if (lex::source_language(config.standard) == lex::SourceLanguage::c) config.nostdincxx = true;
  auto sdk = std::ranges::find_if(r.env, [](const auto& entry) { return entry.first == "SDKROOT"; });
  std::string sdkroot;
  if (sdk != r.env.end() && !sdk->second.empty()) sdkroot = in_cwd(r, sdk->second);
  return pp::with_system_dirs(std::move(config), r.cwd, sdkroot);
}

std::expected<std::string, std::error_code> read_disk(const std::string& path, std::size_t max_bytes = std::string::npos) {
  const auto io_error = [] {
    return std::unexpected(std::error_code(errno ? errno : EIO, std::generic_category()));
  };
  const auto close = [](std::FILE* file) { std::fclose(file); };
  errno = 0;
  const std::unique_ptr<std::FILE, decltype(close)> file(std::fopen(path.c_str(), "rb"), close);
  if (!file) return io_error();

  struct stat info{};
  if (::fstat(::fileno(file.get()), &info) != 0) return io_error();
  if (S_ISDIR(info.st_mode)) return std::unexpected(std::make_error_code(std::errc::is_a_directory));

  std::array<char, 64 * 1024> buffer;
  std::string bytes;
  for (;;) {
    errno = 0;
    const auto count = std::fread(buffer.data(), 1, buffer.size(), file.get());
    if (std::ferror(file.get())) return io_error();
    if (count == 0) return bytes;
    if (count > max_bytes - bytes.size()) return std::unexpected(std::make_error_code(std::errc::file_too_large));
    bytes.append(buffer.data(), count);
  }
}

// Fingerprint the running image once, independent of its name, install path or mtime.
std::optional<Fp128> tuning_compiler_fingerprint() {
  if constexpr (!detail::tuning_image_is_compiler) return std::nullopt;
  static const auto build = [] -> std::optional<Fp128> {
    const auto path = detail::tuning_use_procfs ? std::string("/proc/self/exe")
                                               : pp::detail::executable_path().value_or("");
    std::ifstream file(path, std::ios::binary);
    Hasher hash;
    std::array<char, 64 * 1024> bytes;
    while (file.read(bytes.data(), bytes.size())) hash.bytes(std::span<const char>(bytes));
    if (!file.eof() || file.bad()) return std::nullopt;
    hash.bytes(std::span<const char>(bytes.data(), static_cast<std::size_t>(file.gcount())));
    return hash.finish();
  }();
  return build;
}

// Configured Darwin runtime inputs share snapshots while their size and mtime match.
// Explicit archive operands take a fresh snapshot per request (#951).
std::expected<obj::archive::input, std::error_code> read_archive(const std::string& name, const std::string& path,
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
  if (ec) return std::unexpected(ec);
  std::filesystem::file_time_type modified{};
  if (configured_runtime) {
    modified = std::filesystem::last_write_time(path, ec);
    if (ec) return std::unexpected(ec);
    std::lock_guard lock(mutex);
    if (const auto it = cache.find(path); it != cache.end() && it->second.size == size && it->second.modified == modified)
      return obj::archive::input(name, it->second.bytes);
  }
  auto text = read_disk(path);
  if (!text) return std::unexpected(text.error());
  if (!configured_runtime) return obj::archive::input(name, std::move(*text));
  auto bytes = std::make_shared<const std::string>(std::move(*text));
  std::lock_guard lock(mutex);
  cache.insert_or_assign(path, entry{size, modified, bytes});
  return obj::archive::input(name, std::move(bytes));
}

pipeline::Message link_input_problem(std::string text) {
  return {.offset = std::nullopt, .text = diagnostics::display_diagnostic_text(text), .where = "ycxx",
          .code = "driver.link_input"};
}

constexpr std::string_view elf_magic = "\x7f" "ELF";

pipeline::Message malformed_elf_input(std::string reason, bool configured = false) {
  auto problem = link_input_problem(std::move(reason));
  problem.help = configured ? "check the toolchain installation and the selected sysroot for an intact file"
                            : "rebuild this link input for the selected target, or replace it with an intact file";
  return problem;
}

pipeline::Message unreadable_link_input(std::string_view kind, std::string_view path,
                                        std::error_code error, std::string help = {}) {
  const bool directory = error == std::errc::is_a_directory;
  auto problem = link_input_problem(std::format("cannot read {} '{}': {}", kind, path,
      directory ? "the path is a directory" : error.message()));
  if (help.empty()) {
    if (directory) help = "replace the directory with the path to the file you want to link";
    else if (error == std::errc::no_such_file_or_directory || error == std::errc::not_a_directory)
      help = "check the input path, or build the file before linking";
    else if (error == std::errc::permission_denied)
      help = "check that the input file and its parent directories are accessible";
    else help = "check that the input is a readable file";
  }
  problem.code = "driver.unreadable_link_input";
  problem.help = std::move(help);
  return problem;
}

// Warning policy applies once to the whole diagnostic. Editor clients receive that same
// selected record, including its sources and notes, before the terminal presentation step.
class Renderer {
 public:
  Renderer(std::string& err, std::string_view path, const Options& options, bool terminal,
           std::vector<pipeline::Message>* diagnostics = nullptr, std::string* trace_errors = nullptr)
      : err_(err), path_(path), options_(options), diagnostics_(diagnostics),
        colors_(!options.plain_diagnostics && options.color_diagnostics.value_or(terminal)),
        trace_errors_(trace_errors) {}

  bool diagnostic(const pipeline::Message& m) {
    if (!options_.warnings.emits(m.error, m.warning)) return false;
    const bool error = options_.warnings.is_error(m.error, m.warning);
    if (trace_errors_ && error) pipeline::render_diagnostic(*trace_errors_, m, path_, true, false, false);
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
  std::string* trace_errors_;
};

bool rejects_source_standard(const Options& options, const SourceInput& source) {
  if (source.foreign_standard.empty()) return false;
  return options.warnings.emits(source.foreign_standard_is_error, lex::Warning::uncontrolled) &&
         options.warnings.is_error(source.foreign_standard_is_error, lex::Warning::uncontrolled);
}

bool render_source_standard(Renderer& render, const SourceInput& source) {
  if (source.foreign_standard.empty()) return false;
  return render.diagnostic({.offset = std::nullopt, .error = source.foreign_standard_is_error,
      .text = std::format("'{}' does not apply to {} source", source.foreign_standard, language_option(source.standard)),
      .where = {}, .code = "driver.language_standard_mismatch"});
}

// Preprocesses one source to `d.out` (`-E`), with no engine work; false after reporting errors.
bool preprocess_unit(Done& d, pp::Session& ps, pp::Host& host, const Options& options,
                     bool terminal, const std::string& path, const std::string& text,
                     std::vector<pipeline::Message>* diagnostics, std::string* trace_errors) {
  const bool rich_diagnostics = diagnostics || trace_errors || !options.plain_diagnostics;
  std::map<pp::FileId, pipeline::DiagnosticFile> files;
  auto [out, messages] = [&] {
    std::lock_guard lock(ps.mutex);
    pp::HostScope source_snapshot(ps.files, host);
    auto result = pp::preprocess_to_text(ps, text, path);
    auto& messages = result.second;
    std::erase_if(messages, [&](const pp::TextDiagnostic& value) {
      return !options.warnings.emits(value.message.error, value.message.warning);
    });
    // Save excerpts from this request's source generation. Proposal lowering cannot yet
    // map offsets from the lowered file back to its authored text.
    if (rich_diagnostics && ps.config.source_proposals().empty() && !messages.empty()) {
      const pp::FileId main = ps.files.id(path);
      const auto capture = [&](pp::FileId file) {
        if (files.contains(file)) return;
        const std::string& name = file == main ? path : ps.files.path(file);
        if (name.starts_with('<')) return;
        if (const auto* source = ps.files.content(file)) files.try_emplace(file, name, source->text, true);
      };
      for (const auto& message : messages) {
        capture(message.primary.file);
        if (message.macro_definition) capture(message.macro_definition->file);
      }
    }
    return result;
  }();
  const auto range = [&](pp::TextDiagnostic::Site site) -> std::optional<pipeline::DiagnosticSource> {
    const auto file = files.find(site.file);
    if (file == files.end()) return std::nullopt;
    return file->second.range(site.offset, site.last_token_offset.value_or(site.offset), false);
  };
  d.out += out;
  bool errors = false;
  Renderer render(d.err, path, options, terminal, diagnostics, trace_errors);
  for (auto& [message, kind, primary, definition] : messages) {
    pipeline::Message placed{primary.offset, message.error, std::move(message.text),
                             std::format("{}:{}:{}", message.file, message.line, message.column), 0, message.warning};
    if (rich_diagnostics) {
      placed.source = range(primary);
      pipeline::describe_lexical_diagnostic(placed, kind);
      if (definition) {
        if (auto source = range(*definition))
          placed.notes.push_back({lex::render(lex::LexDiag::macro_defined_here, {}), std::move(source)});
      }
      if (kind == lex::LexDiag::include_not_found && options.pp.target != pp::native_target) {
        placed.notes.push_back(
            {"for cross-target vendor headers, supply --sysroot=<path> or --sdk=<bundle>", std::nullopt});
      }
    }
    errors |= render.diagnostic(placed);
  }
  return !errors;
}

std::int32_t fail(Done& d, std::string_view message) {
  std::format_to(std::back_inserter(d.err), "ycxx: error: {}\n", message);
  return d.exit_status = 1;
}

pipeline::Message tuning_problem(std::string_view path, const std::expected<std::string, std::error_code>& text,
                                const pipeline::TuningError& error) {
  const auto shown_path = ycxx::diagnostics::display_diagnostic_text(path);
  pipeline::Message message{.offset = std::nullopt, .text = ycxx::diagnostics::display_diagnostic_text(error.message),
                            .where = shown_path, .code = "driver.tuning_profile"};
  if (text && error.range) {
    const auto [begin, end] = *error.range;
    const ycxx::diagnostics::LineTable lines(*text);
    const auto first = lines.line_column(static_cast<std::uint32_t>(begin));
    const auto last = lines.line_column(static_cast<std::uint32_t>(end));
    const auto start = lines.start_of(first.line);
    const auto length = std::min(text->find_first_of("\r\n", start), text->size());
    message.offset = static_cast<std::uint32_t>(begin);
    message.where = std::format("{}:{}:{}", shown_path, first.line, first.column);
    message.source = pipeline::DiagnosticSource{std::string(path), first, last, text->substr(start, length - start)};
    if (!error.pointer.empty())
      message.notes.push_back({std::format("in tuning profile field {}",
                                           ycxx::diagnostics::display_diagnostic_text(error.pointer))});
    message.help = "export a fresh JSON profile from an eligible Codegen event with 'tools/tuning-profile'";
  } else {
    if (!text) message.text = std::format("cannot read tuning profile '{}': {}", shown_path, message.text);
    message.where = "ycxx";
  }
  return message;
}

void fail_invocation(Done& d, const InvocationProblem& problem, bool terminal, bool json) {
  pipeline::render_diagnostic(d.err, problem.message, "ycxx", true, problem.plain,
                              !json && !problem.plain && problem.colors.value_or(terminal));
  d.exit_status = 1;
}

void trace_driver_failure(pipeline::Session& session, engine::Tracer* tracer, std::string_view kind,
                          std::string key, std::string errors, engine::SourceSpan span = {}) {
  if (!tracer || errors.empty()) return;
  engine::TraceEvent event;
  event.id = session.db().reserve_trace_id();
  event.kind = kind;
  event.key = std::move(key);
  event.start = event.end = std::chrono::steady_clock::now();
  event.outcome = engine::Outcome::failed;
  event.errors = std::move(errors);
  event.span = std::move(span);
  tracer->event(std::move(event));
}

void trace_driver_failure(pipeline::Session& session, engine::Tracer* tracer, std::string_view kind,
                          std::string key, const pipeline::Message& message) {
  if (!tracer) return;
  std::string errors;
  message.append_trace_error(errors, tracer);
  engine::SourceSpan span;
  if (const auto& origin = message.source)
    span = {origin->file, origin->first.line, origin->first.column, origin->first.line, origin->first.column};
  trace_driver_failure(session, tracer, kind, std::move(key), std::move(errors), std::move(span));
}

engine::TraceEvent tuning_input(pipeline::Session& session, std::string_view target,
                               pipeline::OptimizationMode baseline, std::optional<Fp128> build,
                               std::string_view status, const json::Array& rule_loads) {
  engine::TraceEvent event;
  event.id = session.db().reserve_trace_id();
  event.kind = "CompilerTuning";
  event.key = target;
  event.outcome = engine::Outcome::input;
  const auto compiler = build ? std::format("{:016x}{:016x}", build->hi, build->lo) : "unavailable";
  event.value = std::format("compiler={} target={} profile={}", compiler, target, status);
  if (!rule_loads.empty()) event.value += "\ntuning_loads=" + json::dump(rule_loads);
  json::Array contracts;
  for (const auto& contract : pipeline::tuning_contracts)
    if (contract.supports(target) && contract.baseline == baseline)
      contracts.emplace_back(json::Object{{"decision", std::string(contract.decision)},
                                           {"phase", std::string(contract.phase)}, {"input", std::string(contract.input)},
                                           {"action", std::string(contract.action)},
                                           {"strategy", std::string(contract.strategy_name)},
                                           {"baseline", std::string(pipeline::optimization_mode_name(baseline))}});
  if (!contracts.empty()) event.value += "\ntuning_contracts=" + json::dump(contracts);
  return event;
}

Done answer_query(const Options& options) {
  Done d;
  if (options.query == Options::Query::targets) {
    for (std::string_view triple : ast::supported_target_triples) {
      d.out += triple;
      d.out.push_back('\n');
    }
    return d;
  }
  std::string answer = ast::format_target_spec(options.pp.target_spec());
  if (options.query == Options::Query::include) {
    answer = std::string(pp::resource_include_dir(*options.pp.target));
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

bool is_source_path(std::string_view path) { return source_standard_for_path(path).has_value(); }

std::optional<Done> driver_query(std::span<const std::string> argv, bool terminal, bool json) {
  if (!std::ranges::any_of(argv, [](std::string_view arg) { return query_option(arg) != Options::Query::none; }))
    return std::nullopt;
  auto opts = parse_options(views(argv));
  if (!opts) {
    // The token scan above is only a shortcut. A query spelling can be another option's operand.
    if (opts.error().query == Options::Query::none) return std::nullopt;
    Done d;
    fail_invocation(d, opts.error(), terminal, json);
    return d;
  }
  if (opts->query == Options::Query::none) return std::nullopt;
  return answer_query(*opts);
}

Done startup_failure(const Request& request, const pipeline::Message& message) {
  auto parsed = parse_options(views(request.argv));
  Options options;
  if (parsed) {
    options = std::move(*parsed);
  } else {
    options.plain_diagnostics = parsed.error().plain;
    options.color_diagnostics = parsed.error().colors;
  }
  if (request.json_diagnostics) options.color_diagnostics = false;
  Done failure;
  failure.exit_status = 2;
  Renderer(failure.err, "ycxx", options, request.color_diagnostics).diagnostic(message);
  return failure;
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

DiagnosticStyle diagnostic_style(std::span<const std::string> argv) {
  // Launcher checks can fail before the invocation would need any compiler input.
  if (auto options = parse_options(views(argv), /*validate_invocation=*/false))
    return {options->plain_diagnostics, options->color_diagnostics.value_or(diagnostic_terminal())};
  return {.plain = true, .colors = false};
}

Threads threads() {
  Threads t;
  t.count = std::max(1u, std::thread::hardware_concurrency());
  // Tests that request a perturbed schedule must see when their setting was rejected.
  const auto number = [&](const char* name, const char* code, const char* fallback,
                          const char* help) -> std::optional<std::uint64_t> {
    const char* v = std::getenv(name);
    if (!v || !*v) return std::nullopt;
    std::uint64_t n = 0;
    auto [p, ec] = std::from_chars(v, v + std::strlen(v), n);
    if (ec == std::errc{} && *p == '\0') return n;
    const auto why = ec == std::errc::result_out_of_range ? "the value does not fit in an unsigned 64-bit integer"
                                                         : "expected an unsigned decimal integer";
    t.warnings.push_back({.offset = std::nullopt, .error = false,
                          .text = std::format("ignoring {}={:?}: {}", name, std::string_view(v), why),
                          .where = "ycxx", .notes = {{fallback}}, .code = code, .help = help});
    return std::nullopt;
  };
  if (auto n = number("YCXX_THREADS", "driver.worker_count",
                      "choosing the worker count from the available CPUs",
                      "set YCXX_THREADS to a number from 1 to 256, or unset it to use the default"); n && *n > 0)
    t.count = static_cast<unsigned>(std::min<std::uint64_t>(*n, 256));
  t.chaos_seed = number("YCXX_CHAOS_SEED", "driver.chaos_seed", "using the usual worker scheduling",
                        "set YCXX_CHAOS_SEED to an unsigned decimal seed, or unset it to use the default scheduling");
  return t;
}

std::string render_worker_warnings(const Threads& t, const Request* request) {
  std::string out;
  if (t.warnings.empty()) return out;
  bool plain = false;
  bool colors = false;
  if (request) {
    if (auto options = parse_options(views(request->argv))) {
      plain = options->plain_diagnostics;
      colors = !request->json_diagnostics && options->color_diagnostics.value_or(request->color_diagnostics);
    } else {
      // An invalid invocation may have requested plain output before its options were rejected.
      plain = true;
    }
  }
  for (const auto& warning : t.warnings) pipeline::render_diagnostic(out, warning, "ycxx", false, plain, !plain && colors);
  return out;
}

std::optional<std::string> first_input(std::span<const std::string> argv) {
  auto opts = parse_options(views(argv));
  if (!opts || opts->query != Options::Query::none) return std::nullopt;
  if (!opts->sources.empty()) return opts->sources.front().path;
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

std::string dependency_output_name(const Options& opts, const std::string& object) {
  return opts.dependency_path ? *opts.dependency_path : std::filesystem::path(object).replace_extension(".d").native();
}

std::expected<DependencyFile, std::string> make_dependencies(
    const Request& r, const Options& opts, const std::string& object, const std::vector<std::string>& dependencies) {
  DependencyFile out{.path = dependency_output_name(opts, object), .rule = {}};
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
  const auto append_dependency = [&](const std::string& path) {
    if (!seen.insert(absolute_in(r, path)).second) return true;
    out.rule.append(trailing, '\\');
    out.rule += ' ';
    const auto slashes = append_make_path(out.rule, path);
    if (!slashes) return false;
    trailing = *slashes;
    return true;
  };
  for (const std::string& path : dependencies)
    if (!append_dependency(path)) return bad_path;
  if (opts.tuning_profile && !append_dependency(*opts.tuning_profile)) return bad_path;
  // Keep a final backslash separate from the newline so it cannot continue the rule.
  if (trailing != 0) out.rule += ' ';
  out.rule += '\n';
  return out;
}

// The writers replace the leaf, including a symlink there. Resolve the parent as the
// filesystem does so paths through directory aliases name the same destination.
std::expected<std::filesystem::path, std::error_code> output_destination(const std::filesystem::path& path) {
  std::error_code ec;
  const auto parent = path.parent_path();
  auto directory = std::filesystem::canonical(parent.empty() ? std::filesystem::path(".") : parent, ec);
  if (ec) return std::unexpected(ec);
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

std::string unit_output_name(const Options& opts, const SourceInput& source) {
  if (opts.output) return *opts.output;
  if (opts.stop == Options::Stop::interface)
    return std::filesystem::path(source.path).filename().replace_extension(".ycmi").native();
  return source.object_name().native();
}

std::string_view output_kind(Options::Stop stop) {
  switch (stop) {
    case Options::Stop::object: return "object";
    case Options::Stop::interface: return "interface";
    case Options::Stop::link: return "link";
    case Options::Stop::preprocess:
    case Options::Stop::syntax: return {};
  }
  std::unreachable();
}

class SourcePaths {
 public:
  SourcePaths(const Request& r, std::span<const SourceInput> sources) {
    std::set<std::filesystem::path> seen;
    auto remember = [&](const std::filesystem::path& path, std::string_view spelling) {
      if (!seen.insert(path).second) return;
      if (!entries_.try_emplace(output_destination(path).value_or(path), spelling).second) return;
      if (const auto id = identity(path)) identities_.try_emplace(*id, spelling);
    };
    for (const auto& source : sources) {
      // Session::absolute normalizes the unit's path before reading. Preserve the written
      // alias too for paths that walk through a symlink before reaching a '..' component.
      remember(absolute_in(r, source.path), source.path);
      remember(in_cwd(r, source.path), source.path);
    }
  }

  std::optional<pipeline::Message> collision(const Request& r, const std::string& output, std::string_view kind) {
    // Publication uses the destination as written. Resolve the parent and follow the leaf
    // for the identity check, so both a directory entry and an alias of its file are protected.
    const std::filesystem::path target = in_cwd(r, output);
    const auto [probe, inserted] = destinations_.try_emplace(target);
    if (inserted) probe->second = find_source(target);
    if (!probe->second) return std::nullopt;
    return pipeline::Message{.offset = std::nullopt,
        .text = std::format("{} output '{}' would overwrite source input '{}'", kind,
                            diagnostics::display_diagnostic_text(output),
                            diagnostics::display_diagnostic_text(*probe->second)),
        .where = "ycxx", .code = std::format("driver.{}_overwrites_source", kind)};
  }

 private:
  using FileIdentity = std::pair<dev_t, ino_t>;

  static std::optional<FileIdentity> identity(const std::filesystem::path& path) {
    struct stat status{};
    if (::stat(path.c_str(), &status) != 0) return std::nullopt;
    return FileIdentity{status.st_dev, status.st_ino};
  }

  std::optional<std::string_view> find_source(const std::filesystem::path& target) const {
    const auto entry = entries_.find(output_destination(target).value_or(target));
    if (entry != entries_.end()) return entry->second;
    if (const auto id = identity(target)) {
      const auto source = identities_.find(*id);
      if (source != identities_.end()) return source->second;
    }
    return std::nullopt;
  }

  std::map<std::filesystem::path, std::string_view> entries_;
  std::map<FileIdentity, std::string_view> identities_;
  std::map<std::filesystem::path, std::optional<std::string_view>> destinations_;
};

std::optional<pipeline::Message> request_source_output_collision(const Request& r, const Options& opts) {
  const auto kind = output_kind(opts.stop);
  if (kind.empty() || opts.sources.empty()) return std::nullopt;
  if (opts.stop == Options::Stop::link &&
      std::ranges::any_of(opts.sources, [&](const auto& source) { return rejects_source_standard(opts, source); }))
    return std::nullopt;
  SourcePaths sources(r, opts.sources);
  if (opts.stop == Options::Stop::link) return sources.collision(r, opts.output.value_or("a.out"), kind);
  for (const auto& source : opts.sources) {
    if (rejects_source_standard(opts, source)) continue;
    const auto output = unit_output_name(opts, source);
    auto collision = sources.collision(r, output, kind);
    if (!collision && opts.dependencies)
      collision = sources.collision(r, dependency_output_name(opts, output), "dependency");
    if (collision) return collision;
  }
  return std::nullopt;
}

pipeline::Message publication_error(std::string text, std::string help = {}) {
  return {.offset = std::nullopt, .text = std::move(text), .where = "ycxx",
          .code = "driver.output_publication", .help = std::move(help)};
}

std::string with_io_reason(std::string text, int reason) {
  if (reason != 0) text += ": " + std::generic_category().message(reason);
  return text;
}

// Stage a complete rule beside its destination, using a unique temporary file for each writer.
std::expected<std::filesystem::path, pipeline::Message> stage_dependencies(
    const DependencyFile& dep, const std::filesystem::path& path) {
  std::error_code ec;
  using std::filesystem::file_type;
  const auto type = std::filesystem::symlink_status(path, ec).type();
  if (type == file_type::directory)
    return std::unexpected(publication_error(std::format("cannot write dependency file '{}': it is a directory", dep.path),
                                            "pass a file path to '-MF' to name the dependency file"));
  if (type != file_type::regular && type != file_type::symlink && type != file_type::not_found)
    return std::unexpected(publication_error(std::format("cannot write dependency file '{}': {}", dep.path,
        ec ? ec.message() : "the destination must be a regular file or symbolic link")));
  auto staging = (path.parent_path() / ".ycxx-dep-XXXXXX").native();
  const int fd = ::mkstemp(staging.data());
  if (fd < 0) {
    const int reason = errno;
    return std::unexpected(publication_error(with_io_reason(
        std::format("cannot stage dependency file '{}'", dep.path), reason)));
  }
  int reason = 0;
  if (std::FILE* stream = ::fdopen(fd, "wb")) {
    errno = 0;
    const auto written = std::fwrite(dep.rule.data(), 1, dep.rule.size(), stream);
    if (written != dep.rule.size()) reason = errno;
    errno = 0;
    const int closed = std::fclose(stream);
    if (closed == 0 && written == dep.rule.size()) return std::filesystem::path(staging);
    if (closed != 0 && reason == 0) reason = errno;
  } else {
    reason = errno;
    ::close(fd);
  }
  std::filesystem::remove(staging, ec);
  return std::unexpected(publication_error(with_io_reason(
      std::format("cannot write the staged dependency file for '{}'", dep.path), reason)));
}

// Publish a complete regular object with the usual creation permissions. Devices and pipes
// still use the ordinary writer and have no newly installed file to retire.
std::expected<std::optional<struct stat>, pipeline::Message> write_paired_object(
    const Output& output, const std::filesystem::path& path) {
  std::error_code ec;
  using std::filesystem::file_type;
  const auto type = std::filesystem::symlink_status(path, ec).type();
  if (type != file_type::regular && type != file_type::symlink && type != file_type::not_found) {
    if (auto error = pipeline::write_file(path, output.bytes, output.executable, output.path))
      return std::unexpected(publication_error(std::move(*error)));
    return std::nullopt;
  }

  auto name = (path.parent_path() / ".ycxx-obj-XXXXXX").native();
  if (!::mkdtemp(name.data())) {
    const int reason = errno;
    return std::unexpected(publication_error(with_io_reason(
        std::format("cannot stage object file '{}'", output.path), reason)));
  }
  const std::filesystem::path directory(name);
  const auto staged = directory / "object";
  auto write_error = pipeline::write_file(staged, output.bytes, output.executable, output.path);
  const auto entry = write_error ? std::nullopt : output_entry(staged);
  const bool ready = entry && S_ISREG(entry->st_mode);
  std::error_code install;
  if (ready) std::filesystem::rename(staged, path, install);
  if (!ready || install) std::filesystem::remove(staged, ec);
  std::filesystem::remove(directory, ec);
  if (!ready) {
    auto message = publication_error(std::format("cannot stage object file '{}'", output.path));
    if (write_error) message.notes.push_back({std::move(*write_error)});
    return std::unexpected(std::move(message));
  }
  if (install)
    return std::unexpected(publication_error(std::format("cannot replace object file '{}': {}", output.path, install.message())));
  return entry;
}

std::optional<pipeline::Message> write_object_and_dependencies(const Output& output, const DependencyFile& dep) {
  const auto object_path = output_destination(output.path);
  if (!object_path) return publication_error(std::format("cannot open '{}' for writing: {}", output.path, object_path.error().message()));
  const auto dep_path = output_destination(dep.path);
  if (!dep_path) return publication_error(std::format("cannot open dependency file '{}' for writing: {}", dep.path, dep_path.error().message()));
  const auto collision = [&] {
    auto message = publication_error("the dependency file and object output must be different paths",
                                     "use '-MF' to name a dependency file separate from the object output");
    message.notes.push_back({std::format("dependency file '{}' and object output '{}' name the same entry", dep.path, output.path)});
    return message;
  };
  if (*object_path == *dep_path) return collision();
  // A single link proves two spellings name one existing entry. Distinct links can share an inode.
  if (const auto before = output_entry(*object_path); before && before->st_nlink == 1) {
    if (const auto existing = output_entry(*dep_path); existing && same_inode(*before, *existing)) return collision();
  }
  auto staged = stage_dependencies(dep, *dep_path);
  if (!staged) return staged.error();

  std::error_code ec;
  const auto published = write_paired_object(output, *object_path);
  if (!published) {
    std::filesystem::remove(*staged, ec);
    return published.error();
  }
  pipeline::Message error;
  const auto existing = output_entry(*dep_path);
  if (*published && existing && same_inode(**published, *existing)) {
    // The second spelling can resolve to the fresh object on a case-insensitive filesystem.
    error = collision();
  } else {
    std::filesystem::rename(*staged, *dep_path, ec);
    if (!ec) return std::nullopt;
    error = publication_error(std::format("cannot replace dependency file '{}': {}", dep.path, ec.message()));
  }
  // A fresh object with an old depfile could make the next build miss required work.
  const auto current = output_entry(*object_path);
  if (*published && current && same_inode(**published, *current)) {
    std::filesystem::remove(*object_path, ec);
    if (ec) error.notes.push_back({std::format("cannot remove newly written object '{}': {}", output.path, ec.message())});
  }
  std::filesystem::remove(*staged, ec);
  return error;
}

}  // namespace

std::vector<std::string> sources_of(const Request& r) {
  auto opts = parse_options(views(r.argv));
  if (!opts || opts->query != Options::Query::none) return {};
  return opts->sources | std::views::transform([&](const SourceInput& source) { return absolute_in(r, source.path); }) |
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

// Retain the supported syntax-check options. For a database entry, resolve the language at the
// listed operand before removing options for the other language in a mixed spec invocation.
std::optional<lex::SourceStandard> checking_options(std::span<const std::string_view> args,
                                                   std::optional<lex::SourceStandard> standard,
                                                   Request& check, std::string_view listed_source = {}) {
  auto& out = check.argv;
  pp::Config scratch;
  const bool from_database = !listed_source.empty();
  auto listed_standard = source_standard_for_path(listed_source);
  std::string_view language;
  struct LanguageOption {
    std::size_t index;
    lex::SourceStandard standard;
    bool filter_in_mixed_spec_only;
  };
  std::vector<LanguageOption> language_options;
  bool has_c = false, has_cxx = false;
  constexpr std::string_view ignored_with_operand[] = {
      "-MF", "-MT", "-o", "--dynamic-linker", "-Xlinker", "-Xassembler", "-Xpreprocessor", "-Xclang", "-mllvm",
      "-include", "-imacros", "-include-pch", "-isysroot", "-idirafter", "-L", "-l", "-e", "--entry",
      "--export", "--export-if-defined", "-u", "--undefined", "-z", "--global-base", "--initial-memory",
      "--max-memory", "--allow-undefined-symbol", "--allow-undefined-file"};
  for (std::size_t i = 0; i < args.size(); ++i) {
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
    } else if (args[i] == "--sdk" && i + 1 < args.size()) {
      out.emplace_back(args[i]);
      out.emplace_back(args[++i]);
    } else if (args[i].starts_with("--sdk=")) {
      out.emplace_back(args[i]);
    } else if (args[i].starts_with("-x")) {
      if (args[i] == "-x" && (i + 1 == args.size() || args[i + 1].starts_with('-'))) continue;
      language = args[i] == "-x" ? args[++i] : args[i].substr(2);
      if (language == "none") language = {};
      if (language == "c-header") language = "c";
      if (language == "c++-header") language = "c++";
    } else if (std::ranges::contains(ignored_with_operand, args[i])) {
      if (i + 1 < args.size()) ++i;
    } else if (const auto requested = source_standard_for_option(args[i])) {
      if (!standard || *requested == *standard) {
        language_options.push_back({out.size(), *requested, true});
        out.emplace_back(args[i]);
      }
    } else if (args[i] == "-pedantic-errors") {
      // Forward the C preprocessing promotion, retaining its position among the warning flags.
      language_options.push_back({out.size(), lex::SourceStandard::c23, false});
      out.emplace_back(args[i]);
    } else if (args[i].starts_with("-ftemplate-depth=") ||
               args[i].starts_with("-fclass-call-abi=") || args[i].starts_with("-fcompat=") || args[i] == "-fcompat" ||
               warning_option(args[i]) || args[i] == "-w" || args[i] == "-Werror" || args[i] == "-Wno-error" ||
               args[i] == "-fcheck-policies") {
      out.emplace_back(args[i]);
    } else if (from_database && !args[i].starts_with('-')) {
      const auto operand = language.empty() ? source_standard_for_path(args[i]) : source_standard_for_language(language);
      has_c |= operand == lex::SourceStandard::c23;
      has_cxx |= operand == lex::SourceStandard::cxx26;
      if (listed_source.empty()) continue;
      const auto path = absolute_in(check, args[i]);
      std::error_code ec;
      if (path == listed_source ||
          std::filesystem::weakly_canonical(path, ec).generic_string<char>() == listed_source) {
        listed_standard = operand;
        listed_source = {};
      }
    }
  }
  // In spec mode a mixed request assigns its standard flags to their own languages. Drop
  // the unrelated flags without moving the options the syntax check retains.
  const bool mixed_spec = from_database && has_c && has_cxx && scratch.compatibility == ast::Compatibility::spec;
  if (const auto source_standard = standard ? standard : listed_standard) {
    for (const auto& [index, requested, only_mixed] : language_options | std::views::reverse) {
      if (requested != *source_standard && (!only_mixed || mixed_spec))
        out.erase(out.begin() + static_cast<std::ptrdiff_t>(index));
    }
  }
  return listed_standard;
}

void append_check_source(Request& check, std::string_view source, lex::SourceStandard standard) {
  check.argv.emplace_back("-fsyntax-only");
  if (source_standard_for_path(source) != standard) {
    check.argv.emplace_back("-x");
    check.argv.emplace_back(language_option(standard));
  }
  check.argv.emplace_back(source);
}

}  // namespace

std::optional<Request> check_command(std::span<const std::string> args, std::string cwd, std::string_view source,
                                     std::vector<std::pair<std::string, std::string>> env) {
  Request one{{}, std::move(cwd), std::move(env), 0};
  const auto standard = checking_options(views(args), std::nullopt, one, source);
  if (!standard) return std::nullopt;
  append_check_source(one, source, *standard);
  return one;
}

std::optional<Request> check_one(const Request& r, std::string_view source) {
  auto opts = parse_options(views(r.argv));
  if (!opts || opts->query != Options::Query::none) return std::nullopt;
  const auto input = std::ranges::find_if(opts->sources, [&](const SourceInput& candidate) {
    return absolute_in(r, candidate.path) == source;
  });
  if (input == opts->sources.end()) return std::nullopt;
  Request one{{}, r.cwd, r.env, r.build_time};
  // Restore the resolved language at the selected source's position. A later override in
  // the original invocation must not change this check.
  checking_options(views(r.argv), input->standard, one);
  if (!input->foreign_standard.empty()) one.argv.emplace_back(input->foreign_standard);
  append_check_source(one, input->path, input->standard);
  return one;
}

namespace {

// Loads a declarative portable SDK bundle (`<sdk_dir>/ycxx-sdk.json`) and merges its include
// directories, library directories, optional sysroot, and predefined macros into `opts` (#3681).
std::expected<void, InvocationProblem> apply_sdk_bundle(Options& opts, const Request& r) {
  auto bad = [&](std::string text, std::string help = {}, std::string_view code = "driver.invalid_argument") {
    return std::unexpected(InvocationProblem{
        {.offset = std::nullopt, .text = std::move(text), .where = "ycxx", .code = std::string(code), .help = std::move(help)},
        opts.query, opts.plain_diagnostics, opts.color_diagnostics});
  };
  namespace fs = std::filesystem;
  const fs::path sdk_dir = fs::path(in_cwd(r, opts.sdk)).lexically_normal();
  const fs::path manifest_path = sdk_dir / "ycxx-sdk.json";
  std::error_code ec;
  if (!fs::is_directory(sdk_dir, ec)) {
    return bad(std::format("SDK bundle directory '{}' does not exist", opts.sdk),
               "pass the path to a directory containing 'ycxx-sdk.json'");
  }
  if (!fs::is_regular_file(manifest_path, ec)) {
    return bad(std::format("SDK bundle '{}' is missing 'ycxx-sdk.json'", opts.sdk),
               "add a 'ycxx-sdk.json' manifest with {\"schema\": 1, \"include_dirs\": [...], \"lib_dirs\": [...]}");
  }
  std::ifstream in(manifest_path, std::ios::binary);
  if (!in) return bad(std::format("cannot read SDK manifest '{}'", manifest_path.generic_string<char>()));
  const std::string text((std::istreambuf_iterator<char>(in)), std::istreambuf_iterator<char>());
  auto parsed = json::parse(text);
  if (!parsed) {
    return bad(std::format("invalid JSON in SDK manifest '{}': {}", manifest_path.generic_string<char>(), parsed.error()));
  }
  const json::Json& root = *parsed;
  if (!root.object()) {
    return bad(std::format("SDK manifest '{}' must be a JSON object", manifest_path.generic_string<char>()));
  }
  const json::Json* schema = root["schema"];
  if (!schema || !schema->number() || *schema->number() != 1.0) {
    return bad(std::format("SDK manifest '{}' must declare \"schema\": 1", manifest_path.generic_string<char>()));
  }
  if (const json::Json* target_val = root["target"]) {
    const std::string* triple = target_val->string();
    if (!triple || triple->empty())
      return bad(std::format("SDK manifest '{}' field 'target' must be a non-empty string",
                             manifest_path.generic_string<char>()));
    auto sdk_target = ast::parse_target(*triple);
    if (!sdk_target) {
      return bad(std::format("SDK manifest '{}' declares unsupported target '{}'",
                             manifest_path.generic_string<char>(), *triple));
    }
    if (sdk_target->target != opts.pp.target) {
      return bad(std::format("SDK bundle '{}' targets '{}', which does not match '--target={}'",
                             opts.sdk, sdk_target->target->triple, opts.pp.target->triple),
                 std::format("select '--target={}' or supply an SDK bundle for '{}'",
                             sdk_target->target->triple, opts.pp.target->triple));
    }
  }
  if (const json::Json* sysroot_val = root["sysroot"]) {
    const std::string* sr = sysroot_val->string();
    if (!sr || sr->empty())
      return bad(std::format("SDK manifest '{}' field 'sysroot' must be a non-empty string",
                             manifest_path.generic_string<char>()));
    if (opts.sysroot.empty() && opts.pp.sysroot.empty()) {
      const std::string resolved = (sdk_dir / fs::path(*sr)).lexically_normal().generic_string<char>();
      opts.pp.sysroot = resolved;
      opts.sysroot = resolved;
    }
  }
  if (const json::Json* inc_val = root["include_dirs"]) {
    const json::Array* arr = inc_val->array();
    if (!arr)
      return bad(std::format("SDK manifest '{}' field 'include_dirs' must be an array of strings",
                             manifest_path.generic_string<char>()));
    for (const json::Json& item : *arr) {
      const std::string* rel = item.string();
      if (!rel || rel->empty())
        return bad(std::format("SDK manifest '{}' field 'include_dirs' entries must be non-empty strings",
                               manifest_path.generic_string<char>()));
      const std::string resolved = (sdk_dir / fs::path(*rel)).lexically_normal().generic_string<char>();
      if (!std::ranges::contains(opts.pp.angle_dirs, resolved)) opts.pp.angle_dirs.push_back(resolved);
    }
  }
  if (const json::Json* lib_val = root["lib_dirs"]) {
    const json::Array* arr = lib_val->array();
    if (!arr)
      return bad(std::format("SDK manifest '{}' field 'lib_dirs' must be an array of strings",
                             manifest_path.generic_string<char>()));
    for (const json::Json& item : *arr) {
      const std::string* rel = item.string();
      if (!rel || rel->empty())
        return bad(std::format("SDK manifest '{}' field 'lib_dirs' entries must be non-empty strings",
                               manifest_path.generic_string<char>()));
      const std::string resolved = (sdk_dir / fs::path(*rel)).lexically_normal().generic_string<char>();
      if (!std::ranges::contains(opts.library_dirs, resolved)) opts.library_dirs.push_back(resolved);
    }
  }
  if (const json::Json* def_val = root["defines"]) {
    const json::Array* arr = def_val->array();
    if (!arr)
      return bad(std::format("SDK manifest '{}' field 'defines' must be an array of strings",
                             manifest_path.generic_string<char>()));
    for (const json::Json& item : *arr) {
      const std::string* def = item.string();
      if (!def || def->empty())
        return bad(std::format("SDK manifest '{}' field 'defines' entries must be non-empty strings",
                               manifest_path.generic_string<char>()));
      const auto eq = def->find('=');
      if (eq == std::string::npos) {
        opts.pp.macros.emplace_back(*def, std::string("1"));
      } else {
        opts.pp.macros.emplace_back(def->substr(0, eq), def->substr(eq + 1));
      }
    }
  }
  return {};
}

}  // namespace

// The compiler front exits 0 on success and 1 on any error in the input or command line.
Done run(const Request& r, pp::Host& host, pipeline::Session& session, const Stop& stop, bool& stopped,
         Units units, engine::Tracer* tracer, std::vector<pipeline::Message>* diagnostics) {
  Done d;
  stopped = false;
  auto opts = parse_options(views(r.argv));
  if (!opts) {
    const auto& problem = opts.error();
    if (diagnostics) {
      diagnostics->push_back(problem.message);
      d.exit_status = 1;
    } else {
      fail_invocation(d, problem, r.color_diagnostics, r.json_diagnostics);
    }
    trace_driver_failure(session, tracer, "Invocation", "ycxx cxx options", problem.message);
    return d;
  }
  if (opts->query != Options::Query::none) return answer_query(*opts);
  if (r.json_diagnostics) opts->color_diagnostics = false;
  if (const auto collision = request_source_output_collision(r, *opts)) {
    Renderer(d.err, "ycxx", *opts, r.color_diagnostics, diagnostics).diagnostic(*collision);
    trace_driver_failure(session, tracer, "Invocation", "ycxx cxx outputs", *collision);
    d.exit_status = 1;
    return d;
  }
  if (!opts->sdk.empty()) {
    if (auto applied = apply_sdk_bundle(*opts, r); !applied) {
      fail_invocation(d, applied.error(), r.color_diagnostics, r.json_diagnostics);
      trace_driver_failure(session, tracer, "Invocation", "ycxx sdk bundle", applied.error().message);
      return d;
    }
  }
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
  const pp::Config config = std::move(opts->pp);
  std::map<lex::SourceStandard, pp::Session*> preprocessors;
  for (const auto& source : opts->sources) {
    if (rejects_source_standard(*opts, source) || preprocessors.contains(source.standard)) continue;
    pp::Config unit_config = config;
    unit_config.standard = source.standard;
    unit_config.view = units.view;
    preprocessors.emplace(source.standard, &pp::configure(preprocessing_config(std::move(unit_config), r), host));
  }
  auto stats = [&] {
    pp::Session::Stats result;
    for (const auto& [standard, ps] : preprocessors) {
      std::lock_guard lock(ps->mutex);
      result.computed += ps->stats.computed;
      result.reused += ps->stats.reused;
    }
    return result;
  };
  const pp::Session::Stats before = stats();
  auto count_regions = [&] {
    const pp::Session::Stats after = stats();
    d.report.regions_computed = after.computed - before.computed;
    d.report.regions_reused = after.reused - before.reused;
  };
  bool failed = false;
  if (opts->stop == Options::Stop::preprocess) {
    for (const SourceInput& source : opts->sources) {
      const auto& path = source.path;
      std::string trace_errors;
      auto* errors = tracer ? &trace_errors : nullptr;
      Renderer render(d.err, path, *opts, r.color_diagnostics, diagnostics, errors);
      if (render_source_standard(render, source)) {
        failed = true;
        trace_driver_failure(session, tracer, "SourceStandard", path, std::move(trace_errors), {.file = path});
        continue;
      }
      auto text = host.read(absolute_in(r, path));  // never through a host's working directory: requests run at once
      if (!text) {
        render.diagnostic(pipeline::unreadable_source_diagnostic(path));
        failed = true;
      } else {
        auto& ps = *preprocessors.at(source.standard);
        failed = !preprocess_unit(d, ps, host, *opts, r.color_diagnostics, path, *text, diagnostics, errors) || failed;
      }
      if (!trace_errors.empty()) {
        engine::SourceSpan span;
        if (text) span.file = path;
        trace_driver_failure(session, tracer, "Preprocess", path, std::move(trace_errors), std::move(span));
      }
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
              : opts->stop == Options::Stop::interface ? pipeline::Until::interface
                                                    : pipeline::Until::link;
  const pipeline::Until until = key.until;
  key.want_dependencies = opts->dependencies;
  for (const auto& artifact : opts->module_artifacts)
    key.module_artifacts.push_back({artifact.module,
        std::filesystem::path(in_cwd(r, artifact.path)).lexically_normal().generic_string<char>()});
  const auto target_triple = config.target->triple;
  const auto supports_tuning = [&](const pipeline::TuningContract& contract) {
    return contract.supports(target_triple) && contract.baseline == key.optimization;
  };
  std::optional<engine::TraceEvent> tuning_trace;
  if ((key.until == pipeline::Until::object || key.until == pipeline::Until::link) && !opts->sources.empty() &&
      (opts->tuning_profile || (tracer && tracer->values() && std::ranges::any_of(pipeline::tuning_contracts, supports_tuning)))) {
    const auto build = tuning_compiler_fingerprint();
    std::string_view status = "none";
    json::Array rule_loads;
    if (const auto& path = opts->tuning_profile) {
      const auto text = read_disk(in_cwd(r, *path), 4 * 1024 * 1024);
      auto profile = text ? pipeline::parse_tuning_profile(*text)
                          : std::unexpected(pipeline::TuningError{text.error().message()});
      if (!profile) {
        const InvocationProblem problem{tuning_problem(*path, text, profile.error()),
                                        opts->query, opts->plain_diagnostics, opts->color_diagnostics};
        fail_invocation(d, problem, r.color_diagnostics, r.json_diagnostics);
        trace_driver_failure(session, tracer, "CompilerTuning", *path, problem.message);
        return d;
      }
      const auto load_status = [&](const pipeline::TuningProfileRule& entry) -> std::string_view {
        const auto& contract = pipeline::tuning_contracts[entry.rule.contract];
        if (!std::ranges::contains(entry.targets, target_triple)) return "target_mismatch";
        if (!contract.supports(target_triple)) return "unsupported_target";
        if (!build) return "compiler_unavailable";
        if (entry.compiler != *build) return "stale_compiler";
        if (contract.baseline != key.optimization) return "baseline_mismatch";
        return "eligible";
      };
      std::vector<pipeline::TuningRule> active;
      for (auto& entry : *profile) {
        const auto rule_status = load_status(entry);
        if (status == "none") status = rule_status;
        else if (status != rule_status) status = "inactive";
        if (tracer && tracer->values())
          rule_loads.emplace_back(json::Object{{"id", entry.rule.id}, {"status", std::string(rule_status)}});
        if (rule_status == "eligible") active.push_back(std::move(entry.rule));
      }
      if (!active.empty()) {
        status = active.size() == profile->size() ? "loaded" : "partially_loaded";
        key.tuning = session.tuning(std::move(active));
      }
    }
    if (tracer && tracer->values())
      tuning_trace = tuning_input(session, target_triple, key.optimization, build, status, rule_loads);
  }
  for (const SourceInput& source : opts->sources) {
    if (rejects_source_standard(*opts, source)) continue;
    key.units.push_back(session.unit({source.path, r.cwd, preprocessors.at(source.standard)->config,
                                      source.object_name().native()}));
  }
  // A mismatched source cannot enter the link. Compile the remaining inputs to report their
  // own diagnostics, but keep the original stop so an attempted link does not publish objects.
  if (key.until == pipeline::Until::link && key.units.size() != opts->sources.size())
    key.until = pipeline::Until::object;
  std::filesystem::path out = opts->output.value_or("a.out");
  // An unusable link input is reported after the units' diagnostics, and only when they compiled.
  std::optional<pipeline::Message> bad_input;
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
          bad_input = unreadable_link_input("object file", path, file.error());
          break;
        }
        if (link::elf::hosted::classify(file->bytes()) != link::elf::hosted::input_kind::object) {
          bad_input = link_input_problem(std::format("'{}': expected an ELF relocatable object", path));
          break;
        }
        hosted->operands.push_back({false, hosted->files.size()});
        hosted->files.push_back({link::elf::hosted::input_kind::object, std::move(*file)});
      }
    } else if (opts->hosted_linux) {
      hosted.emplace();
      const bool is_aarch64 = config.target == &ast::aarch64_linux;
      const std::string exe_path = pp::detail::executable_path().value_or("");
      // AArch64's runtime is found at run time, beside this binary and under the sysroot.
      const std::string sysroot = opts->sysroot.empty() ? std::string() : in_cwd(r, opts->sysroot);
      std::expected<pipeline::LinuxRuntime, std::string> found =
          is_aarch64
              ? pipeline::aarch64_linux_runtime(exe_path, sysroot, !opts->nostdlibxx)
              : std::expected<pipeline::LinuxRuntime, std::string>(pipeline::linux_runtime());
      const bool use_abi_manifest = sysroot.empty() && (!found || found->interpreter.empty());
      if (!use_abi_manifest && !found) bad_input = link_input_problem(std::move(found.error()));
      const pipeline::LinuxRuntime runtime = found.value_or(pipeline::LinuxRuntime{});
      hosted->options.interpreter = use_abi_manifest ? std::string() : runtime.interpreter;
      if (use_abi_manifest) {
        hosted->options.manifest = is_aarch64 ? link::abi_manifest_kind::glibc_aarch64
                                              : link::abi_manifest_kind::glibc_x86_64;
        hosted->options.target_version = {
            config.target_version.major, config.target_version.minor, config.target_version.patch};
      }
      if (!use_abi_manifest && !opts->nostdlibxx) {
        hosted->options.undefined = runtime.undefined;
        hosted->options.export_dynamic = runtime.export_dynamic;
      }
      namespace hl = link::elf::hosted;
      // A linker script (glibc's libc.so and libm.so) stands for the inputs it lists.
      const auto add = [&](this const auto& self, const std::string& path, std::string_view kind,
                           bool configured, bool as_needed, int depth) -> bool {
        auto file = read_archive(path, in_cwd(r, path), configured);
        if (!file) {
          bad_input = unreadable_link_input(kind, path, file.error(),
              configured ? "check the toolchain installation and the selected sysroot" : "");
          return false;
        }
        if (const auto input_kind = hl::classify(file->bytes())) {
          hosted->operands.push_back({false, hosted->files.size()});
          hosted->files.push_back({*input_kind, std::move(*file), as_needed});
          return true;
        }
        if (const auto contents = file->bytes(); contents.starts_with(elf_magic)) {
          const auto bytes = std::span(reinterpret_cast<const std::uint8_t*>(contents.data()), contents.size());
          auto object = obj::elf::read_object(bytes, path);
          auto reason = object ? std::format("{}: expected an ELF relocatable object or shared object", path)
                               : std::move(object.error());
          bad_input = malformed_elf_input(std::move(reason), configured);
          return false;
        }
        auto listed = hl::read_script(file->bytes());
        if (!listed || depth > 4) {
          bad_input = link_input_problem(
              std::format("{}: {}", path, listed ? "linker scripts nest too deeply" : listed.error()));
          return false;
        }
        // A script under the sysroot names the sysroot's files by their paths on the target.
        for (const auto& item : *listed) {
          std::string listed_path = item.path;
          if (!sysroot.empty() && path.starts_with(sysroot) && !listed_path.starts_with(sysroot))
            listed_path = (std::filesystem::path(sysroot) / std::filesystem::path(listed_path).relative_path()).native();
          if (!self(listed_path, "linker script input", configured, as_needed || item.as_needed, depth + 1))
            return false;
        }
        return true;
      };
      bool ok = !bad_input;
      if (use_abi_manifest) {
        if (!opts->nostartfiles) {
          std::string crt = pipeline::linux_glibc_startup_elf(is_aarch64);
          hosted->operands.push_back({false, hosted->files.size()});
          hosted->files.push_back({hl::input_kind::object,
                                   obj::archive::input{"<ycxx glibc startup>", std::move(crt)}, false});
        }
      } else {
        for (const auto& path : runtime.startup) ok = ok && add(path, "runtime input", true, false, 0);
      }
      for (const auto [kind, index] : opts->operands) {
        if (!ok) break;
        if (kind == Kind::source) hosted->operands.push_back({true, index});
        else if (kind == Kind::object) ok = add(opts->objects[index], "object file", false, false, 0);
        else ok = add(opts->archives[index].spec, "archive", false, false, 0);
      }
      for (const auto& path : opts->libraries) ok = ok && add(path, "linker input", false, false, 0);
      if (ok && config.openmp) {
        auto path = pipeline::openmp_runtime_archive(exe_path);
        if (path.empty()) {
          bad_input = link_input_problem("this build of ycxx has no OpenMP runtime archive");
          ok = false;
        } else {
          ok = add(path, "OpenMP runtime archive", true, false, 0);
        }
      }
      if (use_abi_manifest) {
        if (ok && !opts->nostdlibxx) {
          std::error_code ec;
          for (const std::filesystem::path& base :
               {pipeline::installed_runtime_dir(exe_path, config.target->triple),
                pipeline::cached_runtime_dir(config.target->triple)}) {
            if (base.empty()) continue;
            if (!std::filesystem::is_regular_file(base / "libycxx.a", ec)) continue;
            ok = ok && add((base / "libycxx.a").native(), "C++ runtime input", true, false, 0);
            if (std::filesystem::is_regular_file(base / "libycxx-abi.a", ec))
              ok = ok && add((base / "libycxx-abi.a").native(), "C++ runtime input", true, false, 0);
            if (std::filesystem::is_regular_file(base / "libgcc_eh.a", ec))
              ok = ok && add((base / "libgcc_eh.a").native(), "runtime input", true, false, 0);
            if (std::filesystem::is_regular_file(base / "libgcc.a", ec))
              ok = ok && add((base / "libgcc.a").native(), "runtime input", true, false, 0);
            if (std::filesystem::is_regular_file(base / "link-options", ec)) {
              std::ifstream options(base / "link-options");
              for (std::string line; std::getline(options, line);) {
                if (line.starts_with("-Wl,-u,"))
                  hosted->options.undefined.push_back(line.substr(7));
                else if (line.starts_with("-Wl,--export-dynamic-symbol="))
                  hosted->options.export_dynamic.push_back(line.substr(28));
              }
            }
            break;
          }
        }
      } else {
        if (!opts->nostdlibxx)
          for (const auto& path : runtime.cxx) ok = ok && add(path, "C++ runtime input", true, false, 0);
        for (const auto& path : runtime.system) ok = ok && add(path, "system runtime input", true, false, 0);
        for (const auto& path : runtime.finish) ok = ok && add(path, "runtime input", true, false, 0);
      }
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
        bad_input = link_input_problem(std::move(found.error()));
      } else {
        const auto expected_arch = pipeline::object_target(*config.target);
        for (const std::string& crt_path : found->startup) {
          auto text = read_disk(crt_path);
          if (!text) {
            bad_input = unreadable_link_input("runtime object", crt_path, text.error());
            break;
          }
          const auto bytes = std::span(reinterpret_cast<const std::uint8_t*>(text->data()), text->size());
          auto o = obj::wasm::read_object(bytes, crt_path);
          if (!o) {
            bad_input = link_input_problem(std::move(o.error()));
            break;
          }
          if (o->arch != expected_arch) {
            bad_input = link_input_problem(std::format("{}: object target '{}' does not match '--target={}'", crt_path,
                                    o->arch == obj::target::wasm64 ? "wasm64" : "wasm32", config.target->triple));
            break;
          }
          final_operands.push_back({Kind::object, objects.size()});
          objects.push_back(std::move(*o));
        }
        if (!bad_input && found->synthesize_reactor_init) {
          final_operands.push_back({Kind::object, objects.size()});
          objects.push_back(
              pipeline::wasm_reactor_startup(config.target->architecture == ast::Architecture::wasm64));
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
                bad_input = link_input_problem(std::format("cannot find '-l{}'", entry.spec));
                break;
              }
            } else {
              open_path = in_cwd(r, entry.spec);
            }
            auto archive = read_archive(display_path, open_path, false);
            if (!archive) {
              bad_input = unreadable_link_input("archive", display_path, archive.error());
              break;
            }
            final_operands.push_back({Kind::archive, archives.size()});
            archives.push_back(std::move(*archive));
            continue;
          }
          const auto& path = opts->objects[index];
          auto text = read_disk(in_cwd(r, path));
          if (!text) {
            bad_input = unreadable_link_input("object file", path, text.error());
            break;
          }
          const auto bytes = std::span(reinterpret_cast<const std::uint8_t*>(text->data()), text->size());
          auto o = obj::wasm::read_object(bytes, path);
          if (!o) {
            bad_input = link_input_problem(std::move(o.error()));
            break;
          }
          if (o->arch != expected_arch) {
            bad_input = link_input_problem(std::format("{}: object target '{}' does not match '--target={}'", path,
                                    o->arch == obj::target::wasm64 ? "wasm64" : "wasm32", config.target->triple));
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
              bad_input = unreadable_link_input("runtime archive", ar_path, archive.error());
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
            bad_input = link_input_problem(std::format("cannot find '-l{}'", entry.spec));
            break;
          }
        } else {
          open_path = in_cwd(r, entry.spec);
        }
        auto archive = read_archive(display_path, open_path, configured_runtime);
        if (!archive) {
          bad_input = configured_runtime
                          ? unreadable_link_input("libycxx's runtime archive", display_path, archive.error(),
                              "rebuild ycxx, or link without libycxx using '-nostdlib++'")
                          : unreadable_link_input("archive", display_path, archive.error());
          break;
        }
        archives.push_back(std::move(*archive));
        continue;
      }
      const auto& path = opts->objects[index];
      auto text = read_disk(in_cwd(r, path));
      if (!text) {
        bad_input = unreadable_link_input("object file", path, text.error());
        break;
      }
      const auto bytes = std::span(reinterpret_cast<const std::uint8_t*>(text->data()), text->size());
      auto o = config.target->object_format == ast::ObjectFormat::elf
                   ? obj::elf::read_object(bytes, path)
                   : config.target->object_format == ast::ObjectFormat::wasm
                         ? obj::wasm::read_object(bytes, path)
                         : obj::macho::read_object(bytes, path);
      if (!o) {
        bad_input = config.target->object_format == ast::ObjectFormat::elf && text->starts_with(elf_magic)
            ? malformed_elf_input(std::move(o.error())) : link_input_problem(std::move(o.error()));
        break;
      }
      if (config.target->is_wasm() && o->arch != pipeline::object_target(*config.target)) {
        bad_input = link_input_problem(std::format("{}: object target '{}' does not match '--target={}'", path,
                                o->arch == obj::target::wasm64 ? "wasm64" : "wasm32", config.target->triple));
        break;
      }
      objects.push_back(std::move(*o));
    }
    if (!bad_input && config.target->is_wasm()) {
      for (const std::string& file_path : opts->allow_undefined_files) {
        auto text = read_disk(in_cwd(r, file_path));
        if (!text) {
          bad_input = unreadable_link_input("allow-undefined file", file_path, text.error());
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
          bad_input = unreadable_link_input("shared object", path, text.error());
          break;
        }
        const std::span bytes(reinterpret_cast<const std::uint8_t*>(text->data()), text->size());
        auto library = link::elf::read_shared_object(bytes, path);
        if (!library) {
          bad_input = link_input_problem(std::move(library.error()));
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
          bad_input = unreadable_link_input("dynamic library", path, text.error());
          break;
        }
        const std::span bytes(reinterpret_cast<const std::uint8_t*>(text->data()), text->size());
        auto library = link::read_dylib(bytes, path);
        if (!library) {
          bad_input = link_input_problem(std::move(library.error()));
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
         std::move(opts->install_name), std::move(darwin_dylibs), std::move(hosted), std::move(wasm_options), key.tuning,
         key.module_artifacts});
  }
  pipeline::RunStats rs;
  std::optional<WarningTracer> warning_tracer;
  if (tracer) warning_tracer.emplace(*tracer, opts->warnings, std::move(tuning_trace));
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

  std::size_t unit = 0;
  for (const auto& source : opts->sources) {
    std::string standard_errors;
    auto* errors = tracer && rejects_source_standard(*opts, source) ? &standard_errors : nullptr;
    Renderer render(d.err, source.path, *opts, r.color_diagnostics, diagnostics, errors);
    if (render_source_standard(render, source)) {
      failed = true;
      trace_driver_failure(session, tracer, "SourceStandard", source.path, std::move(standard_errors),
                           {.file = source.path});
      continue;
    }
    const pipeline::UnitBuilt& u = built->units[unit++];
    bool has_errors = u.front_failed;
    for (const pipeline::Message& m : u.messages) has_errors |= render.diagnostic(m);
    if (!u.readable || has_errors) {
      failed = true;
      continue;
    }
    if (until == pipeline::Until::syntax) continue;
    for (const pipeline::Message& m : u.errors) render.diagnostic(m);
    if (until == pipeline::Until::interface) {
      if (!u.interface_bytes) {
        failed = true;
        continue;
      }
      d.outputs.push_back({unit_output_name(*opts, source), *u.interface_bytes});
      continue;
    }
    if (!u.object) {
      failed = true;
      continue;
    }
    if (until == pipeline::Until::object) {
      Output output;
      output.path = unit_output_name(*opts, source);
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
    auto output = ycxx::diagnostics::display_diagnostic_text(out.native());
    bad_input->notes.push_back({std::format("this invocation links to '{}'", output)});
    Renderer(d.err, "ycxx", *opts, r.color_diagnostics, diagnostics).diagnostic(*bad_input);
    trace_driver_failure(session, tracer, "LinkInputs", std::move(output), *bad_input);
    d.exit_status = 1;
    return d;
  }
  const pipeline::Linked& image = *built->linked;
  if (!image.errors.empty() || !image.diagnostics.empty()) {
    Renderer render(d.err, "ycxx", *opts, r.color_diagnostics, diagnostics);
    for (const std::string& e : image.errors) render.file_level(e);
    for (const pipeline::Message& m : image.diagnostics) render.diagnostic(m);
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
  const SourceInput& source = opts->sources.front();
  if (rejects_source_standard(*opts, source)) return std::nullopt;
  opts->pp.standard = source.standard;
  pp::Config config = preprocessing_config(std::move(opts->pp), r);
  config.view = units.view;
  pp::configure(config, host);
  const pipeline::TuId tu = session.unit({source.path, r.cwd, config, source.object_name().native()});
  auto found = session.run<pipeline::DefinitionAt>({tu, pp::path_id(file), offset});
  return found ? *found : std::nullopt;
}

std::optional<PublicationFailure> write_outputs(Done& d, const Request& r) {
  if (d.outputs.empty()) return std::nullopt;
  const bool traced = r.trace != Trace::off;
  const auto started = traced ? std::chrono::steady_clock::now() : std::chrono::steady_clock::time_point{};
  const auto options = parse_options(views(r.argv));
  const auto kind = options ? output_kind(options->stop) : std::string_view{};
  std::vector<pipeline::Message> failures;
  // The destination may have acquired an alias after a resident compile started.
  if (!kind.empty() && !options->sources.empty()) {
    SourcePaths sources(r, options->sources);
    for (const Output& o : d.outputs) {
      auto error = sources.collision(r, o.path, kind);
      if (!error && o.dependency_file) error = sources.collision(r, o.dependency_file->path, "dependency");
      if (error) failures.push_back(std::move(*error));
    }
  }
  if (failures.empty()) {
    for (const Output& o : d.outputs) {
      if (o.dependency_file) {
        if (auto error = write_object_and_dependencies(o, *o.dependency_file)) failures.push_back(std::move(*error));
      } else if (auto error = pipeline::write_file(o.path, o.bytes, o.executable)) {
        failures.push_back(publication_error(std::move(*error)));
      }
    }
  }
  if (failures.empty()) return std::nullopt;
  const auto duration = traced ? static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(
      std::chrono::steady_clock::now() - started).count()) : 0;

  d.exit_status = 1;
  const bool plain = options && options->plain_diagnostics;
  const bool colors = !r.json_diagnostics && !plain &&
      (options ? options->color_diagnostics.value_or(r.color_diagnostics) : r.color_diagnostics);
  PublicationFailure publication{{}, duration};
  for (const auto& failure : failures) {
    pipeline::render_diagnostic(d.err, failure, "ycxx", true, plain, colors);
    if (traced) failure.append_trace_error(publication.errors, nullptr);
  }
  return traced ? std::optional(std::move(publication)) : std::nullopt;
}

int finish(const Done& d) {
  std::cout << d.out << std::flush;
  std::cerr << d.err << std::flush;
  return d.exit_status;
}

int tuning_command(std::span<const std::string_view> args) {
  constexpr std::string_view usage =
      "usage: ycxx tuning show [--rule ID] [--format=json] PROFILE\n"
      "       ycxx tuning coverage [--format=json] TRACE\n";
  if (args.empty() || args[0] == "--help") {
    std::print("{}", usage);
    return args.empty() ? 2 : 0;
  }
  const bool show = args[0] == "show";
  if (!show && args[0] != "coverage") {
    std::print(std::cerr, "{}", usage);
    return 2;
  }

  bool json = false;
  std::string path;
  std::optional<std::string_view> rule;
  for (std::size_t i = 1; i < args.size(); ++i) {
    const auto arg = args[i];
    if (arg == "--help") {
      std::print("{}", usage);
      return 0;
    }
    if (arg == "--format=json" || arg == "--json") json = true;
    else if (arg == "--rule" && show && !rule && i + 1 < args.size()) rule = args[++i];
    else if ((arg == "-" || !arg.starts_with('-')) && path.empty()) path = arg;
    else {
      std::println(std::cerr, "ycxx: invalid tuning option '{}'", ycxx::diagnostics::display_diagnostic_text(arg));
      return 2;
    }
  }
  if (path.empty()) {
    std::print(std::cerr, "{}", usage);
    return 2;
  }
  if (!show) {
    std::ifstream file;
    if (path != "-") {
      file.open(path, std::ios::binary);
      if (!file) {
        std::println(std::cerr, "ycxx: cannot read engine trace '{}'", ycxx::diagnostics::display_diagnostic_text(path));
        return 1;
      }
    }
    auto coverage = pipeline::summarize_tuning_trace(path == "-" ? std::cin : file, json);
    if (!coverage) {
      std::println(std::cerr, "ycxx: {}", coverage.error());
      return 1;
    }
    std::print("{}", *coverage);
    return 0;
  }

  const auto text = read_disk(path, 4 * 1024 * 1024);
  auto profile = text ? pipeline::parse_tuning_profile(*text)
                      : std::unexpected(pipeline::TuningError{text.error().message()});
  if (!profile) {
    std::string report;
    pipeline::render_diagnostic(report, tuning_problem(path, text, profile.error()), "ycxx",
                                true, false, diagnostic_terminal());
    std::print(std::cerr, "{}", report);
    return 1;
  }
  auto rules = std::span<const pipeline::TuningProfileRule>(*profile);
  if (rule) {
    const auto selected = std::ranges::find_if(rules, [&](const auto& entry) { return entry.rule.id == *rule; });
    if (selected == rules.end()) {
      std::println(std::cerr, "ycxx: no rule '{}' in '{}'", ycxx::diagnostics::display_diagnostic_text(*rule),
                   ycxx::diagnostics::display_diagnostic_text(path));
      return 1;
    }
    rules = rules.subspan(static_cast<std::size_t>(selected - rules.begin()), 1);
  }
  std::print("{}", pipeline::describe_tuning_profile(rules, json));
  return 0;
}

}  // namespace ycxx::compile
