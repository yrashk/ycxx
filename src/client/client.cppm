// The daemon's clients (DECISIONS §4.7, daemon design §7.1): a c++-compatible command line, an
// LSP server and a control interface. `cxx` sends its request to the scope's daemon, starting it if
// needed, and runs the same request in-process on any failure; both paths run `compile::run`, so
// stdout, stderr, the exit status and the outputs are the same.
module;
#include <sys/ioctl.h>

export module ycxx.client;

import std;
import ycxx.execution;
import ycxx.ast;
import ycxx.build.inspection;
import ycxx.build.plan;
import ycxx.build.project;
import ycxx.compile;
import ycxx.daemon;
import ycxx.diagnostics;
import ycxx.engine;
import ycxx.memory;
import ycxx.pipeline;
import ycxx.pp;
import ycxx.trace;

export namespace ycxx::client {
int cxx(std::span<const std::string_view> args);
int build(std::span<const std::string_view> args);
int show(std::span<const std::string_view> args);
int lsp(std::span<const std::string_view> args);
int control(std::span<const std::string_view> args);
}

namespace ycxx::client {
namespace {

// Whether `cxx` uses the daemon: by default, since requests run concurrently in it (#139), with
// an in-process run as the fallback on any failure (daemon design §7.2). `YCXX_DAEMON=0` (or `off`,
// `no`, `false`) turns it off, `YCXX_DAEMON=require` or `--daemon=require` (the tests' hook) make a
// failure to use it an error instead of an in-process run, and `YCXX_NO_DAEMON` set to anything
// but those, or `--no-daemon`, turns it off whatever else says.
enum class Use { off, on, require };

// A value that means "no": unset, empty, `0`, `off`, `no`, `false`.
bool falsy(std::string_view v) { return v.empty() || v == "0" || v == "off" || v == "no" || v == "false"; }

pipeline::Message launcher_problem(std::string text, std::string code, std::string help, bool error = true) {
  return {.offset = std::nullopt, .error = error, .text = std::move(text), .where = "ycxx",
          .code = std::move(code), .help = std::move(help)};
}

pipeline::Message required_daemon_failure(std::string_view cause) {
  auto problem = launcher_problem(std::format("cannot use the required compilation daemon ({})",
                                              diagnostics::display_diagnostic_text(cause)),
      "driver.required_daemon", "fix the daemon setup or pass --no-daemon if local compilation is acceptable");
  problem.notes.push_back({"requiring the daemon disables the local compiler fallback"});
  return problem;
}

Use use_from_environment(std::optional<pipeline::Message>& warning) {
  if (const char* e = std::getenv("YCXX_NO_DAEMON"); e && !falsy(e)) return Use::off;
  const char* e = std::getenv("YCXX_DAEMON");
  std::string_view v = e ? e : "";
  if (v == "require") return Use::require;
  if (e && *e && falsy(v)) return Use::off;
  if (!v.empty() && v != "1" && v != "on" && v != "yes" && v != "true")
    warning = launcher_problem(std::format("ignoring YCXX_DAEMON={:?}: expected a daemon setting", v),
                               "driver.daemon_environment", "set YCXX_DAEMON to on, off, or require", false);
  return Use::on;
}

// Expands `@file` arguments, relative to the client's working directory (§3.2). A file that
// cannot be read stays an argument, as other compilers keep it.
void expand(std::string_view a, std::vector<std::string>& out, int depth) {
  if (a.size() > 1 && a.starts_with('@') && depth < 16) {
    std::ifstream in(std::string(a.substr(1)), std::ios::binary);
    if (in) {
      std::string text{std::istreambuf_iterator<char>(in), {}};
      for (const std::string& w : compile::split_words(text)) expand(w, out, depth + 1);
      return;
    }
  }
  out.emplace_back(a);
}

std::string cwd_now() {
  std::error_code ec;
  return std::filesystem::current_path(ec).native();
}

constexpr std::string_view target_prefix = "--target=";

bool project_target_option(std::string_view arg) {
  return arg == "--target" || arg.starts_with(target_prefix);
}

std::expected<const ast::Target*, std::string> project_target(std::span<const std::string_view> args,
                                                            std::size_t& i) {
  std::string_view triple;
  if (args[i] == "--target") {
    if (i + 1 < args.size() && !args[i + 1].starts_with('-')) triple = args[++i];
  } else {
    triple = args[i].substr(target_prefix.size());
  }
  if (triple.empty()) return std::unexpected("argument to '--target' is missing");
  if (const auto* target = ast::target_for_triple(triple)) return target;
  return std::unexpected(std::format("unsupported target '{}'", triple));
}

// `--trace-engine[=stream|interactive]` (#245): what the request's engine did, as an indented
// log on stderr as it happens, or browsed after the compile.
enum class TraceMode { off, stream, interactive, json };

std::optional<TraceMode> trace_mode_named(std::string_view a) {
  if (a == "--trace-engine" || a == "--trace-engine=stream") return TraceMode::stream;
  if (a == "--trace-engine=interactive") return TraceMode::interactive;
  if (a == "--trace-engine=json") return TraceMode::json;
  return std::nullopt;
}

pipeline::Message unknown_trace_mode(std::string_view flag) {
  return launcher_problem(std::format("unknown trace mode in {:?}", flag), "driver.trace_mode",
                          "use '--trace-engine=stream', '--trace-engine=interactive', or '--trace-engine=json'");
}

// `YCXX_TRACE_ENGINE=stream|interactive` (or `1`): the flag for builds whose command lines a
// build system writes. The flag wins.
TraceMode trace_mode_from_environment(std::optional<pipeline::Message>& warning) {
  const char* e = std::getenv("YCXX_TRACE_ENGINE");
  const std::string_view v = e ? e : "";
  if (falsy(v)) return TraceMode::off;
  if (v == "interactive") return TraceMode::interactive;
  if (v == "json") return TraceMode::json;
  if (v != "stream" && v != "1" && v != "on") {
    warning = launcher_problem(std::format("ignoring YCXX_TRACE_ENGINE={:?}: expected a trace mode", v),
                               "driver.trace_environment",
                               "set YCXX_TRACE_ENGINE to stream, interactive, or json, or unset it to turn tracing off", false);
    warning->notes.push_back({"using stream mode"});
  }
  return TraceMode::stream;
}

void report_launcher(const pipeline::Message& diagnostic, TraceMode mode, compile::DiagnosticStyle style) {
  std::string text;
  pipeline::render_diagnostic(text, diagnostic, "ycxx", diagnostic.error, style.plain,
                              mode != TraceMode::json && !style.plain && style.colors);
  if (mode == TraceMode::json)
    std::println(std::cerr, R"({{"{}":{}}})", diagnostic.error ? "error" : "warning", trace::json_string(text));
  else std::cerr << text;
}

void report_verbose(std::string_view text, TraceMode mode) {
  if (mode == TraceMode::json) std::println(std::cerr, R"({{"note":{}}})", trace::json_string(text));
  else std::println(std::cerr, "{}", text);
}

// A client publication follows all received engine events, including events from a daemon.
struct TraceTail {
  std::uint64_t id = 0;
  std::uint64_t time_ns = 0;

  void observe(std::span<const trace::Event> events) {
    for (const auto& event : events) {
      id = std::max(id, event.id);
      time_ns = std::max(time_ns, event.end_ns);
    }
  }

  trace::Event publication(compile::PublicationFailure failure) const {
    return {.id = id + 1, .kind = "OutputPublication", .key = "compiler outputs",
            .outcome = engine::Outcome::failed, .start_ns = time_ns, .end_ns = time_ns + failure.duration_ns,
            .value = {}, .errors = std::move(failure.errors), .span = {}};
  }

  trace::Event daemon_failure(const pipeline::Message& message) const {
    trace::Event event{.id = id + 1, .kind = "DaemonConnection", .key = "required daemon",
                       .outcome = engine::Outcome::failed, .start_ns = time_ns, .end_ns = time_ns,
                       .value = {}, .errors = {}, .span = {}};
    message.append_trace_error(event.errors, nullptr);
    return event;
  }
};

// Where a request's trace goes: printed batch by batch, or gathered for the browser.
class TraceOut {
 public:
  explicit TraceOut(TraceMode mode)
      : mode_(mode), stream_(std::cerr, {mode != TraceMode::json && trace::colors_for(2), true, mode == TraceMode::json}) {}

  void events(std::span<const trace::Event> batch) {
    tail_.observe(batch);
    if (mode_ == TraceMode::interactive) tree_.add(batch);
    else stream_.batch(batch);
  }
  // From the daemon: times on its clock, made relative to the request's start.
  void batch(daemon::TraceBatch&& b) {
    if (b.end) {
      total_ = b.ended_ns - std::min(b.ended_ns, b.started_ns);
      memory_ = b.memory;
      return;
    }
    trace::rebase(b.events, b.started_ns);
    events(b.events);
  }
  void total(std::uint64_t ns) { total_ = ns; }
  void memory(trace::BuildMemory m) { memory_ = m; }
  void publication(compile::PublicationFailure failure) {
    tail_.time_ns = std::max(tail_.time_ns, total_.value_or(0));
    const auto event = tail_.publication(std::move(failure));
    events(std::span(&event, 1));
    total_ = event.end_ns;
  }
  // A new run of the request (a retry, or the in-process fallback): its trace starts afresh, as
  // event numbers restart in another engine.
  void restart(std::string_view why) {
    if (mode_ == TraceMode::json) std::println(std::cerr, R"({{"restart":{}}})", trace::json_string(why));
    else std::println(std::cerr, "ycxx: {}: tracing it again", why);
    tree_ = {};
    tail_ = {};
    stream_.reset();
    total_.reset();
    memory_.reset();
  }

  // After the compile: the stream's summary, or the browser (the stream, without a terminal).
  void finish() {
    if (mode_ == TraceMode::interactive) {
      if (memory_) tree_.set_memory(*memory_);
      if (trace::browse(tree_)) return;
      std::println(std::cerr, "ycxx: no terminal for --trace-engine=interactive; printing the trace");
      std::vector<trace::Event> all;
      for (const auto& n : tree_.nodes()) all.push_back(n.ev);
      stream_.batch(all);
    }
    stream_.summary(total_, memory_);
  }

 private:
  TraceMode mode_;
  trace::Stream stream_;
  trace::Tree tree_;
  TraceTail tail_;
  std::optional<std::uint64_t> total_;
  std::optional<trace::BuildMemory> memory_;
};

pipeline::Message compiler_worker_failure(unsigned count, std::error_code cause) {
  pipeline::Message message{
      .offset = std::nullopt,
      .text = std::format("cannot start the compiler pool with {} worker thread{}: {}", count,
                          count == 1 ? "" : "s", cause.message()),
      .where = "ycxx cxx", .code = "driver.worker_startup"};
  if (cause == std::errc::resource_unavailable_try_again || cause == std::errc::not_enough_memory)
    message.help = count > 1 ? "retry with YCXX_THREADS=1, or free host resources before retrying"
                             : "free host resources before retrying";
  return message;
}

std::expected<std::unique_ptr<engine::Pool>, pipeline::Message> compiler_workers(const compile::Threads& config) {
  try {
    return std::make_unique<engine::Pool>(config.count, config.chaos_seed);
  } catch (const std::system_error& error) {
    return std::unexpected(compiler_worker_failure(config.count, error.code()));
  } catch (const std::bad_alloc&) {
    return std::unexpected(compiler_worker_failure(config.count, std::make_error_code(std::errc::not_enough_memory)));
  }
}

trace::Event driver_failure_event(std::string_view kind, std::string_view key, const pipeline::Message& message) {
  // The engine never started. Give the driver failure its own trace entry, without a source span.
  trace::Event event;
  event.id = 1;
  event.kind = kind;
  event.key = key;
  event.outcome = engine::Outcome::failed;
  message.append_trace_error(event.errors, nullptr);
  return event;
}

// The request through the daemon; why not, if it could not be answered there. A daemon that
// closed the connection without an answer is started again and asked once more (§7.2).
// A connection another thread may cut (`ycxx cxx --watch`'s browser quitting): its descriptor is
// published under `m` while in use, and `stop` shuts it down, so a build in flight or a wait ends.
struct Interrupt {
  std::mutex m;
  int fd = -1;
  bool stopped = false;
  // Publishes `c`'s descriptor; false when already stopped.
  bool enter(int c) {
    std::lock_guard g(m);
    fd = stopped ? -1 : c;
    return !stopped;
  }
  // Before the connection closes, so `stop` never shuts a reused descriptor.
  void leave() {
    std::lock_guard g(m);
    fd = -1;
  }
  void stop() {
    std::lock_guard g(m);
    stopped = true;
    if (fd >= 0) daemon::shutdown_both(fd);
  }
  bool is_stopped() {
    std::lock_guard g(m);
    return stopped;
  }
};

// `on_trace` gets the request's trace batches; `on_retry` is called before asking a new daemon.
// `instance`, when given, is set to the daemon that answered (`Welcome::instance`); `cut`, when given, can interrupt it.
// `said`, when given, takes the line `verbose` prints instead (a browser has the screen).
using OnTrace = std::function<void(daemon::TraceBatch&&)>;
template <class Done, class Request, class Report>
std::expected<Done, std::string> request_daemon(const std::string& root, Request request, Report report,
                                              const std::function<void()>& on_retry,
                                              std::uint64_t* instance, Interrupt* cut) {
  std::string why;
  for (int attempt = 0; attempt < 2; ++attempt) {
    if (cut && cut->is_stopped()) return std::unexpected("stopped");
    if (attempt > 0 && on_retry) on_retry();
    auto c = daemon::reach(root, true);
    if (!c) return std::unexpected(c.error());
    if (cut && !cut->enter(c->fd.get())) return std::unexpected("stopped");
    auto d = request(*c);
    if (cut) cut->leave();
    if (d) {
      if (instance) *instance = c->welcome.instance;
      report(*c, *d);
      return std::move(*d);
    }
    why = d.error().why;
    if (!d.error().lost) break;
  }
  return std::unexpected(why);
}

std::expected<compile::Done, std::string> through_daemon(const compile::Request& r, bool verbose, TraceMode mode,
                                                         const OnTrace& on_trace = {},
                                                         const std::function<void()>& on_retry = {}, std::uint64_t* instance = nullptr,
                                                         Interrupt* cut = nullptr, std::vector<std::string>* said = nullptr) {
  const std::string root = daemon::root_for(compile::first_input(r.argv), r.cwd);
  return request_daemon<compile::Done>(
      root, [&](daemon::Connection& c) { return daemon::request_compile(c, r, on_trace); },
      [&](const daemon::Connection& c, const compile::Done& d) {
        if (!verbose) return;
        std::string line = std::format("ycxx: answered by daemon {} for {} at revision {} ({} restarts, {} pp regions reused)",
                                       c.welcome.daemon_pid, c.welcome.root, d.report.revision, d.report.restarts, d.report.regions_reused);
        if (said) said->push_back(std::move(line));
        else report_verbose(line, mode);
      }, on_retry, instance, cut);
}

// `compile::finish` for `--trace-engine=json`: stdout as it is, the diagnostics and exit status
// as one JSON line after publication has finished.
int finish_json(const compile::Done& d) {
  std::cout << d.out << std::flush;
  std::println(std::cerr, R"({{"exit_status":{},"diagnostics":{}}})", d.exit_status, trace::json_string(d.err));
  return d.exit_status;
}

std::string project_execution_text(const daemon::ProjectBuildDone& d, bool colors) {
  std::string text;
  if (d.execution_diagnostic) pipeline::render_diagnostic(text, *d.execution_diagnostic, "ycxx", true, false, colors);
  for (const auto& diagnostic : d.link_diagnostics)
    pipeline::render_diagnostic(text, diagnostic, "ycxx", diagnostic.error, false, colors);
  return text;
}

using BuildClock = std::chrono::steady_clock;

bool live_build_terminal() {
  const char* term = std::getenv("TERM");
  return trace::is_terminal(2) && (!term || std::string_view(term) != "dumb");
}

std::string build_duration(BuildClock::duration elapsed) {
  using namespace std::chrono;
  if (elapsed < seconds(1)) return std::format("{}ms", duration_cast<milliseconds>(elapsed).count());
  return std::format("{:.1f}s", duration<double>(elapsed).count());
}

class BuildLine {
 public:
  explicit BuildLine(bool enabled) : enabled_(enabled && live_build_terminal()) {}
  ~BuildLine() { clear(); }
  bool enabled() const { return enabled_; }

  void draw(std::string_view text) {
    struct winsize window{};
    const auto width = ::ioctl(2, TIOCGWINSZ, &window) == 0 && window.ws_col ? window.ws_col : 80;
    std::print(std::cerr, "\r\x1b[2K{}", text.substr(0, width - 1));
    visible_ = true;
  }

  void clear() {
    if (std::exchange(visible_, false)) std::print(std::cerr, "\r\x1b[2K");
  }

 private:
  bool enabled_;
  bool visible_ = false;
};

std::function<void(daemon::ProjectBuildProgress)> project_progress(BuildLine& line, BuildClock::time_point started) {
  if (!line.enabled()) return {};
  return [&line, started, next = started + std::chrono::milliseconds(300)](daemon::ProjectBuildProgress progress) mutable {
    const auto now = BuildClock::now();
    if (now < next) return;
    next = now + std::chrono::milliseconds(250);
    std::string_view phase = "Checking project";
    switch (progress.phase) {
      case ycxx::build::BuildPhase::checking: break;
      case ycxx::build::BuildPhase::running_tools: phase = "Running build tools"; break;
      case ycxx::build::BuildPhase::compiling: phase = "Checking and building C++"; break;
      case ycxx::build::BuildPhase::publishing: phase = "Publishing outputs"; break;
    }
    line.draw(std::format("{} | {}", phase, build_duration(now - started)));
  };
}

std::string project_summary(const daemon::ProjectBuildDone& done, std::string_view target,
                            BuildClock::duration elapsed, bool color, std::string_view previous = {}) {
  const auto display = [](std::string_view value) {
    if (std::ranges::any_of(value, [](unsigned char c) { return c < 32 || c == 127; }))
      return trace::json_string(value);
    return std::string(value);
  };
  const std::string name = display(target);
  std::string result;
  if (done.status != 0) result = std::format("Build failed · {}", name);
  else if (done.queries_executed || done.actions_executed) result = std::format("Built {}", name);
  else if (done.outputs_published) result = std::format("Restored outputs for {}", name);
  else result = std::format("{} is up to date", name);

  std::string tail = std::format(" ({})", build_duration(elapsed));
  if (!previous.empty()) tail += std::format(" · previous executable available at {}", display(previous));
  if (!color) return result + tail;
  return std::format("{}{}\x1b[0m\x1b[2m{}\x1b[0m", done.status == 0 ? "\x1b[32m" : "\x1b[31m", result, tail);
}

int finish_project(const daemon::ProjectBuildDone& d, TraceMode mode, std::string_view target,
                   BuildClock::duration elapsed, bool dry_run, std::string_view previous = {}) {
  std::string planning;
  if (d.planning_diagnostic)
    pipeline::render_diagnostic(planning, *d.planning_diagnostic, "ycxx", true, false,
                                mode != TraceMode::json && compile::diagnostic_terminal());
  if (mode == TraceMode::json) {
    std::string diagnostics;
    const auto append = [&](std::string_view message) {
      if (!diagnostics.empty()) diagnostics += ',';
      diagnostics += trace::json_string(message);
    };
    for (const auto& message : d.diagnostics) append(message);
    if (!planning.empty()) append(planning);
    if (d.execution_diagnostic) {
      std::string text;
      pipeline::render_diagnostic(text, *d.execution_diagnostic, "ycxx", true, false, false);
      append(text);
    }
    for (const auto& diagnostic : d.link_diagnostics) {
      // Keep the existing JSON entry for a linker error without additional diagnostic information.
      if (diagnostic.code.empty()) append(diagnostic.text);
      else {
        std::string text;
        pipeline::render_diagnostic(text, diagnostic, "ycxx", diagnostic.error, false, false);
        append(text);
      }
    }
    std::println(std::cerr, R"({{"status":{},"output":{},"actions_executed":{},"diagnostics":[{}]}})",
                 d.status, trace::json_string(d.output), d.actions_executed, diagnostics);
  } else {
    const auto execution = project_execution_text(d, compile::diagnostic_terminal());
    for (const std::string& diagnostic : d.diagnostics)
      std::print(std::cerr, "{}{}", diagnostic, diagnostic.ends_with('\n') ? "" : "\n");
    if (!planning.empty()) std::cerr << planning;
    if (!execution.empty()) std::cerr << execution;
    if (dry_run) std::print("{}", d.preview);
    else if (mode == TraceMode::off)
      std::println(std::cerr, "{}", project_summary(d, target, elapsed, compile::diagnostic_terminal(), previous));
    if (d.status == 0 && !d.output.empty()) {
      std::println(std::cout, "{}", d.output);
      std::cout << std::flush;
    }
  }
  return d.status;
}

// Seconds since the epoch: a request's `build_time`.
std::int64_t now_seconds() {
  return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

// Waits, through the daemon of `root`, until a file some build read changes after revision `since`
// of daemon `instance` (0: no build was answered) (#245): how many batches changed something (0: the daemon stopped, so the next
// build starts a new one), or nothing when it cannot be asked or was interrupted.
std::optional<std::uint64_t> await_change(const std::string& root, std::uint64_t since, std::uint64_t instance, Interrupt& cut,
                                          bool json, const std::function<void(std::vector<std::string>)>& on_watching,
                                          const std::optional<daemon::WatchedProject>& project) {
  auto c = daemon::reach(root, true);
  if (!c) {
    const std::string why = "--watch: cannot reach the daemon: " + c.error();
    if (json) std::println(std::cerr, R"({{"error":{}}})", trace::json_string(why));
    else std::println(std::cerr, "ycxx: error: {}", why);
    return std::nullopt;
  }
  if (!cut.enter(c->fd.get())) return std::nullopt;
  auto changed = daemon::await_change(*c, since, instance, on_watching, project);
  cut.leave();
  if (cut.is_stopped()) return std::nullopt;
  return changed.value_or(0);
}

struct WatchRun {
  OnTrace trace;
  std::function<void()> retry;
  std::uint64_t& instance;
  Interrupt& cut;
  TraceOut* output = nullptr;
  bool browsing = false;
};
struct WatchAnswer {
  std::uint64_t started_at = 0;
  std::optional<daemon::WatchedProject> project;
  std::string text;  // diagnostics and output for the browser's detail pane
  std::optional<compile::PublicationFailure> publication = std::nullopt;
  std::string project_diagnostics = {};
};
using WatchBuild = std::function<std::expected<WatchAnswer, std::string>(const WatchRun&)>;

// `ycxx cxx --watch` (#245) and `ycxx build --watch` (#1263): builds and waits for inputs to
// change, and builds again, until interrupted. The daemon is what watches the files, so it is
// required. With the stream, each build prints its trace under a header; with the browser, the
// builds run on a thread of their own and each becomes a node of a live tree, holding its
// diagnostics.
int watch_builds(const std::string& root, TraceMode mode, const WatchBuild& build, bool project = false) {
  Interrupt cut;
  const auto build_label = [](std::uint64_t n, std::optional<std::uint64_t> changed) {
    if (n == 1) return std::string("build 1");
    if (!changed || *changed == 0) return std::format("build {}, by a new daemon", n);
    return std::format("build {}, after {} change{}", n, *changed, *changed == 1 ? "" : "s");
  };
  if (mode != TraceMode::interactive || !trace::is_terminal(0)) {
    std::optional<std::uint64_t> changed;
    const TraceMode each = mode == TraceMode::json ? TraceMode::json : TraceMode::stream;
    const bool compact = project && mode == TraceMode::off;
    BuildLine waiting(compact);
    std::optional<std::size_t> last_count;
    for (std::uint64_t n = 1;; ++n) {
      if (mode == TraceMode::json) std::println(std::cerr, R"({{"build":{},"label":{}}})", n, trace::json_string(build_label(n, changed)));
      else if (!compact) std::println(std::cerr, "\n── {}", build_label(n, changed));
      std::optional<TraceOut> traced;
      if (mode != TraceMode::off) traced.emplace(each);
      std::uint64_t instance = 0;
      auto d = build({[&](daemon::TraceBatch&& b) {
        if (traced) traced->batch(std::move(b));
      }, [&] {
        if (traced) traced->restart("the daemon was lost; asking a new one");
      }, instance, cut, traced ? &*traced : nullptr});
      const bool json = mode == TraceMode::json;
      if (!d) {
        if (json) std::println(std::cerr, R"({{"error":{}}})", trace::json_string("the daemon could not build it: " + d.error()));
        else std::println(std::cerr, "ycxx: error: the daemon could not build it: {}", d.error());
      }
      changed = await_change(root, d ? d->started_at : 0, instance, cut, json, [&](std::vector<std::string> paths) {
        if (json) {
          std::string list;
          for (const std::string& p : paths) list += (list.empty() ? "" : ",") + trace::json_string(p);
          std::println(std::cerr, R"({{"watching":[{}]}})", list);
          return;
        }
        if (compact) {
          const auto text = std::format("Watching {} file{} | Ctrl-C to stop", paths.size(), paths.size() == 1 ? "" : "s");
          if (waiting.enabled()) waiting.draw(text);
          else if (last_count != paths.size()) std::println(std::cerr, "{}", text);
          last_count = paths.size();
          return;
        }
        // The project's files by name; the others (system headers) counted.
        std::vector<std::string> own;
        std::size_t others = 0;
        for (const std::string& p : paths) {
          if (p.starts_with(root + "/")) own.push_back(p.substr(root.size() + 1));
          else ++others;
        }
        std::string list;
        for (const std::string& p : own) list += (list.empty() ? "" : ", ") + p;
        std::println(std::cerr, "ycxx: watching {}{}{}; ^C to stop", list.empty() ? "no file of the project" : list,
                     others ? std::format(" and {} other file{} (system headers)", others, others == 1 ? "" : "s") : "",
                     "");
      }, d ? d->project : std::nullopt);
      waiting.clear();
      if (!changed) return 1;
    }
  }

  // The browser on this thread, the builds on another; what they find crosses in `items`.
  struct Item {
    enum { trace, done, files } what = trace;
    std::uint64_t build = 0;
    std::uint64_t space = 0;      // the build's event numbers, apart from every other run's
    std::uint64_t offset_ns = 0;  // the build's start, since the first's, on this process's clock
    daemon::TraceBatch batch;
    std::string label;
    std::string text;  // with `done`: the build's diagnostics and outputs' errors
    std::string project_diagnostics = {};
    std::chrono::steady_clock::time_point received = std::chrono::steady_clock::now();
  };
  struct Shared {
    std::mutex m;
    std::deque<Item> items;
    bool ended = false;
  } shared;
  auto wake = daemon::make_pipe();
  if (!wake) {
    std::println(std::cerr, "ycxx: error: {}", wake.error());
    return 1;
  }
  const int wake_w = wake->second.get();
  const auto post = [&](Item i) {
    {
      std::lock_guard g(shared.m);
      shared.items.push_back(std::move(i));
    }
    char c = 'w';
    daemon::write_all(wake_w, std::as_bytes(std::span(&c, 1)));
  };
  const auto first = std::chrono::steady_clock::now();
  std::jthread builder([&] {
    std::optional<std::uint64_t> changed;
    for (std::uint64_t n = 1; !cut.is_stopped(); ++n) {
      const std::string label = build_label(n, changed);
      const auto offset = static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - first).count());
      // Event numbers restart in another engine (a retry, a new daemon): each run gets a space.
      std::uint64_t run = n << 2;
      std::uint64_t instance = 0;
      TraceTail tail;
      std::optional<daemon::TraceBatch> end;
      auto d = build({[&](daemon::TraceBatch&& b) {
        if (b.end) {
          end = std::move(b);
          return;
        }
        tail.observe(b.events);
        post({Item::trace, n, run, offset, std::move(b), label, {}});
      }, [&] {
        if (end) post({Item::trace, n, run, offset, std::move(*end), label, {}});
        ++run;
        tail = {};
        end.reset();
      }, instance, cut, nullptr, true});
      if (cut.is_stopped()) break;
      if (end) {
        if (d && d->publication) {
          tail.time_ns = std::max(tail.time_ns, end->ended_ns);
          auto event = tail.publication(std::move(*d->publication));
          end->ended_ns = event.end_ns;
          daemon::TraceBatch batch{.label = {}, .started_ns = end->started_ns, .events = {std::move(event)}, .memory = {}};
          post({Item::trace, n, run, offset, std::move(batch), label, {}});
        }
        post({Item::trace, n, run, offset, std::move(*end), label, {}});
      }
      post({Item::done, n, run, offset, {}, label,
            d ? std::move(d->text) : "the daemon could not build it: " + d.error(),
            d ? std::move(d->project_diagnostics) : std::string{}});
      changed = await_change(root, d ? d->started_at : 0, instance, cut, false, [&](std::vector<std::string> paths) {
        std::string text = std::format("\n\nwatching {} file{}:\n", paths.size(), paths.size() == 1 ? "" : "s");
        for (const std::string& p : paths) text += "  " + p + "\n";
        post({Item::files, n, run, offset, {}, label, std::move(text)});
      }, d ? d->project : std::nullopt);
      if (!changed) break;
    }
    std::lock_guard g(shared.m);
    shared.ended = true;
  });

  trace::Tree tree;
  const auto group_of = [](std::uint64_t build) { return (std::uint64_t{1} << 63) | build; };
  std::set<std::uint64_t> opened;
  // Where running cells' times reach (#939): the live batch's `sent_ns` on the tree's clock, when it
  // came on this one.
  std::uint64_t sent_ns = 0;
  auto sent_at = std::chrono::steady_clock::now();
  const auto open = [&](const Item& i, std::uint64_t start_ns) {
    if (opened.insert(i.build).second) tree.open_group(group_of(i.build), i.label, start_ns);
  };
  trace::Feed feed{.fd = wake->first.get(), .pump = [&] {
                     daemon::drain(wake->first.get());
                     std::deque<Item> items;
                     bool ended = false;
                     {
                       std::lock_guard g(shared.m);
                       items.swap(shared.items);
                       ended = shared.ended;
                     }
                     for (Item& i : items) {
                       const std::uint64_t id = group_of(i.build);
                       if (i.what == Item::done) {
                         open(i, i.offset_ns);  // a build that sent no trace still shows its diagnostics
                         tree.annotate(id, std::move(i.text));
                         if (!i.project_diagnostics.empty())
                           tree.annotate_diagnostics(id, std::move(i.project_diagnostics));
                         continue;
                       }
                       if (i.what == Item::files) {
                         tree.annotate(id, std::move(i.text), true);
                         continue;
                       }
                       // Times from the build's own start, placed at its start on this clock; event
                       // numbers in the run's own space.
                       daemon::TraceBatch& b = i.batch;
                       const std::uint64_t start = b.started_ns;
                       trace::rebase(b.events, start);
                       const std::uint64_t space = i.space << 40;
                       for (trace::Event& e : b.events) {
                         e.start_ns += i.offset_ns;
                         e.end_ns += i.offset_ns;
                         e.id += space;
                         if (e.parent != 0) e.parent += space;
                       }
                       open(i, i.offset_ns);
                       if (b.end) {
                         tree.close_group(id, i.offset_ns + (b.ended_ns - std::min(b.ended_ns, start)));
                         tree.set_memory(b.memory);
                       } else if (b.live) {
                         tree.apply(b.events, id);
                         tree.set_memory(b.memory);
                         sent_ns = i.offset_ns + (b.sent_ns - std::min(b.sent_ns, start));
                         sent_at = i.received;
                       } else {
                         tree.add(b.events, id);
                       }
                     }
                     return !ended;
                   },
                   .source = std::format("watching {}", root)};
  feed.tick = [&] {
    tree.advance(sent_ns + static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - sent_at).count()));
    return true;
  };
  trace::browse(tree, &feed);
  // Stops the builder: a build in flight or its wait is cut, and the daemon cancels the build.
  cut.stop();
  return 0;
}

// `--trace-engine=interactive` on a terminal (#939): the browser opens at once and the build runs
// on a thread of its own, through the daemon (its live batches) or in-process (a `trace::Live`),
// so the tree fills in while it runs. The client publishes outputs after compilation so any
// publication failure appears in the trace. Closing early still waits for the build.
int browse_compile(compile::Request r, Use use, bool verbose) {
  r.trace = compile::Trace::live;
  struct Shared {
    std::mutex m;
    std::vector<trace::Event> events;  // came and not yet in the tree
    std::uint64_t generation = 0;      // a new run of the request (a retry, the fallback): a new tree
    std::optional<trace::BuildMemory> memory;
    // The clock of running cells: the trace's `now_ns` at `at` on this process's clock.
    std::uint64_t now_ns = 0;
    std::chrono::steady_clock::time_point at{};
    trace::Live* live = nullptr;           // in-process: the engine's events are taken here
    const memory::Window* window = nullptr;  // in-process: the build's peak so far
    bool ended = false;
    std::expected<compile::Done, std::string> done = std::unexpected(std::string("not built"));
    std::optional<compile::PublicationFailure> publication;
    std::optional<pipeline::Message> daemon_failure;
    std::uint64_t engine_end_ns = 0;
    std::vector<std::string> notes;  // for stderr, once the browser is closed
  } shared;
  std::vector<std::string> said;  // the builder's own: `-v`'s line
  const auto restart = [&](std::string why) {
    std::lock_guard g(shared.m);
    shared.events.clear();
    shared.memory.reset();
    shared.now_ns = 0;
    shared.at = std::chrono::steady_clock::now();
    ++shared.generation;
    shared.notes.push_back(std::format("ycxx: {}: traced again", why));
  };
  // The stack the daemon gives a request's thread: the compile's own recursion runs on it (#178).
  const auto build = [&] {
    if (use != Use::off) {
      auto d = through_daemon(r, verbose, TraceMode::interactive, [&](daemon::TraceBatch&& b) {
        std::lock_guard g(shared.m);
        if (b.end) {
          shared.memory = b.memory;
          shared.engine_end_ns = b.ended_ns - std::min(b.ended_ns, b.started_ns);
          return;
        }
        trace::rebase(b.events, b.started_ns);
        shared.events.append_range(std::move(b.events));
        shared.memory = b.memory;
        shared.now_ns = b.sent_ns - std::min(b.sent_ns, b.started_ns);
        shared.at = std::chrono::steady_clock::now();
      }, [&] { restart("the daemon was lost; asking a new one"); }, nullptr, nullptr, &said);
      if (d || use == Use::require) {
        auto publication = d ? compile::write_outputs(*d, r) : std::nullopt;
        std::lock_guard g(shared.m);
        if (!d) {
          shared.daemon_failure = required_daemon_failure(d.error());
          shared.done = compile::startup_failure(r, *shared.daemon_failure);
        } else {
          shared.done = std::move(d);
        }
        shared.publication = std::move(publication);
        shared.ended = true;
        return;
      }
      if (verbose) restart(std::format("running in-process: {}", d.error()));
      else restart("running in-process");
    }
    const compile::Threads t = compile::threads();
    auto workers = compiler_workers(t);
    if (!workers) {
      auto failed = compile::startup_failure(r, workers.error());
      failed.err.insert(0, compile::render_worker_warnings(t, &r));
      std::lock_guard g(shared.m);
      shared.events.push_back(driver_failure_event("CompilerWorkers", {}, workers.error()));
      shared.done = std::move(failed);
      shared.ended = true;
      return;
    }
    pp::DiskHost disk;
    pipeline::Session session(**workers);
    bool stopped = false;
    const memory::Window window;  // the process's peak while it builds (#274)
    trace::Live live(true);
    {
      std::lock_guard g(shared.m);
      shared.live = &live;
      shared.window = &window;
    }
    compile::Done d = compile::run(r, disk, session, {}, stopped, {}, &live);
    const auto engine_end_ns = live.now_ns();
    d.err.insert(0, compile::render_worker_warnings(t, &r));
    auto publication = compile::write_outputs(d, r);
    std::lock_guard g(shared.m);
    shared.events.append_range(live.take());
    shared.memory = trace::BuildMemory{memory::process().current, window.peak()};
    shared.live = nullptr;
    shared.window = nullptr;
    shared.done = std::move(d);
    shared.publication = std::move(publication);
    shared.engine_end_ns = engine_end_ns;
    shared.ended = true;
  };
  exec::worker_thread builder;
  const auto cannot_start_browser = [&](std::error_code cause) {
    auto failed = compile::startup_failure(r, {.offset = std::nullopt,
        .text = std::format("cannot start the interactive compiler thread: {}", cause.message()),
        .where = "ycxx cxx", .code = "driver.interactive_worker_startup",
        .help = "retry with --trace-engine=stream to collect the trace without the interactive browser"});
    return compile::finish(failed);
  };
  try {
    exec::start_worker(builder, std::size_t{256} << 20, build);
  } catch (const std::system_error& error) {
    return cannot_start_browser(error.code());
  } catch (const std::bad_alloc&) {
    return cannot_start_browser(std::make_error_code(std::errc::not_enough_memory));
  }

  trace::Tree tree;
  TraceTail tail;
  std::uint64_t generation = 0;
  trace::Feed feed;
  feed.source = std::format("building {}", compile::first_input(r.argv).value_or("…"));
  feed.ended = "the build has ended";
  feed.newest_first = false;  // one request: its cells in the order they started, as after a build
  feed.tick = [&] {
    std::vector<trace::Event> events;
    std::optional<compile::PublicationFailure> publication;
    std::optional<pipeline::Message> daemon_failure;
    std::optional<trace::BuildMemory> mem;
    std::uint64_t now = 0;
    bool ended = false;
    {
      std::lock_guard g(shared.m);
      if (shared.generation != generation) {
        generation = shared.generation;
        tree.reset();  // the browser sees it, and lets go of what it held
        tail = {};
      }
      events.swap(shared.events);
      if (shared.live) {
        events.append_range(shared.live->take());
        now = shared.live->now_ns();
        shared.memory = trace::BuildMemory{memory::process().current, shared.window->peak()};
      } else {
        now = shared.now_ns + static_cast<std::uint64_t>(
                                  std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - shared.at).count());
      }
      mem = shared.memory;
      ended = shared.ended;
      if (ended) {
        publication = std::exchange(shared.publication, std::nullopt);
        daemon_failure = std::exchange(shared.daemon_failure, std::nullopt);
        now = shared.engine_end_ns;
      }
    }
    tail.observe(events);
    if (daemon_failure) {
      events.push_back(tail.daemon_failure(*daemon_failure));
    } else if (publication) {
      tail.time_ns = std::max(tail.time_ns, now);
      events.push_back(tail.publication(std::move(*publication)));
    }
    tree.apply(events);
    if (mem) tree.set_memory(*mem);
    if (ended) {
      tree.settle();
      return false;
    }
    tree.advance(now);
    return true;
  };
  const bool browsed = trace::browse(tree, &feed);
  bool ended = false;
  {
    std::lock_guard g(shared.m);
    ended = shared.ended;
  }
  if (browsed && !ended) std::println(std::cerr, "ycxx: the trace browser closed; waiting for the build to end");
  builder.join();
  for (const std::string& n : shared.notes) std::println(std::cerr, "{}", n);
  for (const std::string& n : said) std::println(std::cerr, "{}", n);
  if (!browsed) {
    // The terminal went away after all: the trace as the stream, after the build, as without one.
    std::println(std::cerr, "ycxx: no terminal for --trace-engine=interactive; printing the trace");
    while (feed.tick()) {
    }
    trace::Stream stream(std::cerr, {trace::colors_for(2), true, false});
    std::vector<trace::Event> all;
    for (std::int32_t i : tree.preorder()) all.push_back(tree.node(i).ev);
    stream.batch(all);
    stream.summary(std::nullopt, tree.memory());
  }
  if (!shared.done) {
    std::println(std::cerr, "ycxx: error: {}", shared.done.error());
    return 1;
  }
  return compile::finish(*shared.done);
}

}  // namespace

// The c++-compatible front (compile.cppm has the options). Hidden options for the daemon:
// `--daemon`, `--daemon=require`, `--no-daemon`; `-v` says whether and where the daemon answered.
// `--trace-engine[=stream|interactive]` shows what went through the engine (#245); through the
// daemon, so a second run shows what its warm engine reused. `--watch` builds again whenever a
// file the build read changes.
int cxx(std::span<const std::string_view> args) {
  std::optional<pipeline::Message> daemon_warning;
  Use use = use_from_environment(daemon_warning);
  const char* no = std::getenv("YCXX_NO_DAEMON");
  const bool no_daemon_env = no && !falsy(no);
  bool no_daemon_option = false;
  bool verbose = false;
  std::optional<TraceMode> requested_trace;
  std::optional<pipeline::Message> trace_error;
  bool watch = false;
  std::vector<std::string> argv;
  const auto append = [&](std::string_view word) {
    // After a fatal option error, only collect the remaining argv. A response file may block.
    if (trace_error) argv.emplace_back(word);
    else expand(word, argv, 0);
  };
  for (std::size_t i = 0; i < args.size(); ++i) {
    const std::string_view a = args[i];
    if (a == "-MF" || a == "-MT") {
      argv.emplace_back(a);
      if (i + 1 < args.size()) append(args[++i]);
    } else if (auto m = trace_mode_named(a)) requested_trace = *m;
    else if (a.starts_with("--trace-engine=")) {
      if (!trace_error) trace_error = unknown_trace_mode(a);
    } else if (a == "--watch") watch = true;
    else if (a == "--no-daemon") no_daemon_option = true;
    else if (a == "--daemon") use = use == Use::require ? use : Use::on;
    else if (a == "--daemon=require") use = Use::require;
    else if (a == "-v") verbose = true;
    else append(a);
  }
  if (no_daemon_option || no_daemon_env) use = Use::off;
  std::optional<pipeline::Message> trace_warning;
  const TraceMode trace_mode = requested_trace ? *requested_trace : trace_mode_from_environment(trace_warning);
  std::optional<compile::DiagnosticStyle> style;
  const auto report = [&](const pipeline::Message& diagnostic) {
    if (!style) style = compile::diagnostic_style(argv);
    report_launcher(diagnostic, trace_mode, *style);
  };
  if (daemon_warning) {
    if (use == Use::off) daemon_warning->notes.push_back({"this invocation runs without the daemon"});
    else if (use == Use::require) daemon_warning->notes.push_back({"this invocation requires the daemon"});
    else daemon_warning->notes.push_back({"using the daemon when available"});
    report(*daemon_warning);
  }
  if (trace_warning) report(*trace_warning);
  if (trace_error) {
    report(*trace_error);
    return 1;
  }
  // Counting memory serves a trace (#274): without one nothing reads the counts, and every
  // allocation from here on pays only a load and a branch.
  if (trace_mode == TraceMode::off) memory::disable();

  const bool diagnostic_terminal = compile::diagnostic_terminal();
  if (auto query = compile::driver_query(argv, diagnostic_terminal, trace_mode == TraceMode::json)) {
    if (!query->problem || trace_mode == TraceMode::off) return compile::finish(query->done);
    const auto event = driver_failure_event("DriverQuery", "ycxx cxx query", *query->problem);
    TraceOut output(trace_mode);
    output.events(std::span(&event, 1));
    if (trace_mode == TraceMode::interactive) {
      output.finish();
      return compile::finish(query->done);
    }
    const int status = trace_mode == TraceMode::json ? finish_json(query->done) : compile::finish(query->done);
    output.finish();
    return status;
  }

  if (watch && use == Use::off) {
    std::string help;
    if (no_daemon_option) help = "remove '--no-daemon'";
    if (no_daemon_env) help += help.empty() ? "unset YCXX_NO_DAEMON" : " and unset YCXX_NO_DAEMON";
    help += help.empty() ? "pass '--daemon' or set YCXX_DAEMON to on" : ", then pass '--daemon'";
    auto problem = launcher_problem("'--watch' needs the daemon to watch for file changes", "driver.watch_daemon",
                                    std::move(help));
    if (no_daemon_option) problem.notes.push_back({"'--no-daemon' disables the daemon"});
    if (no_daemon_env) problem.notes.push_back({"YCXX_NO_DAEMON disables the daemon"});
    if (!no_daemon_option && !no_daemon_env) problem.notes.push_back({"YCXX_DAEMON disables the daemon"});
    report(problem);
    return 2;
  }

  compile::Request r{std::move(argv), cwd_now(), compile::environment_now(), now_seconds()};
  r.color_diagnostics = diagnostic_terminal;
  r.json_diagnostics = trace_mode == TraceMode::json;
  if (watch) {
    if (trace_mode != TraceMode::off)
      r.trace = trace_mode == TraceMode::stream ? compile::Trace::events : compile::Trace::values;
    // The browser shows each build while it runs (#939).
    if (trace_mode == TraceMode::interactive && trace::is_terminal(0)) r.trace = compile::Trace::live;
    return watch_builds(daemon::root_for(compile::first_input(r.argv), r.cwd), trace_mode,
        [&](const WatchRun& run) -> std::expected<WatchAnswer, std::string> {
          r.build_time = now_seconds();
          auto d = through_daemon(r, verbose, trace_mode, run.trace, run.retry, &run.instance, &run.cut);
          if (!d) return std::unexpected(std::move(d.error()));
          WatchAnswer answer{d->report.started_at, std::nullopt, {}};
          auto publication = compile::write_outputs(*d, r);
          if (run.browsing) {
            answer.publication = std::move(publication);
            answer.text = d->out + d->err;
            if (answer.text.empty()) answer.text = d->exit_status == 0 ? "built, no diagnostics" : "failed";
          } else {
            if (run.output && publication) run.output->publication(std::move(*publication));
            if (trace_mode == TraceMode::json) finish_json(*d);
            else compile::finish(*d);
            if (run.output) run.output->finish();
          }
          return answer;
        });
  }
  // The browser while the build runs (#939), when there is a terminal for it; without one, the
  // trace is gathered and printed as the stream after the build, as before.
  if (trace_mode == TraceMode::interactive && trace::has_terminal()) return browse_compile(std::move(r), use, verbose);
  std::optional<TraceOut> traced;
  if (trace_mode != TraceMode::off) {
    traced.emplace(trace_mode);
    // The browser shows values; the stream does not, and skips rendering them.
    r.trace = trace_mode == TraceMode::stream ? compile::Trace::events : compile::Trace::values;
  }
  const auto finish = [&](compile::Done& d) {
    auto publication = compile::write_outputs(d, r);
    if (traced && publication) traced->publication(std::move(*publication));
    const int status = trace_mode == TraceMode::json ? finish_json(d) : compile::finish(d);
    if (traced) traced->finish();
    return status;
  };
  if (use != Use::off) {
    auto d = through_daemon(r, verbose, trace_mode, [&](daemon::TraceBatch&& b) {
      if (traced) traced->batch(std::move(b));
    }, [&] {
      if (traced) traced->restart("the daemon was lost; asking a new one");
    });
    if (d) return finish(*d);
    if (use == Use::require) {
      report_launcher(required_daemon_failure(d.error()), trace_mode, compile::diagnostic_style(r.argv));
      return 2;
    }
    if (verbose) report_verbose(std::format("ycxx: running in-process: {}", d.error()), trace_mode);
    if (traced) traced->restart("running in-process");
  }
  const compile::Threads t = compile::threads();
  auto workers = compiler_workers(t);
  if (!workers) {
    if (traced) {
      const auto event = driver_failure_event("CompilerWorkers", {}, workers.error());
      traced->events(std::span(&event, 1));
    }
    auto failed = compile::startup_failure(r, workers.error());
    failed.err.insert(0, compile::render_worker_warnings(t, &r));
    return finish(failed);
  }
  pp::DiskHost disk;
  pipeline::Session session(**workers);
  bool stopped = false;
  std::optional<trace::Collector> collector;
  std::optional<memory::Window> window;  // the process's peak while it builds (#274)
  if (traced) window.emplace();
  const auto start = std::chrono::steady_clock::now();
  if (traced) collector.emplace([&](std::span<const trace::Event> batch) { traced->events(batch); }, r.trace == compile::Trace::values, start);
  compile::Done d = compile::run(r, disk, session, {}, stopped, {}, collector ? &*collector : nullptr);
  d.err.insert(0, compile::render_worker_warnings(t, &r));
  if (collector) {
    collector->finish();
    traced->total(static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - start).count()));
    traced->memory({memory::process().current, window->peak()});
  }
  return finish(d);
}

// Project builds use the resident session so action and compiler results survive requests.
int build(std::span<const std::string_view> args) {
  constexpr std::string_view usage = "usage: ycxx build <target> [--target TRIPLE] [--watch] [--probe-toolchain]"
                                     " [--trace-engine=stream|interactive|json]\n"
                                     "       ycxx build <target> [--target TRIPLE] --dry-run";
  std::string target;
  std::optional<TraceMode> requested_trace;
  std::optional<pipeline::Message> invalid;
  const ast::Target* native_target = nullptr;
  bool watch = false;
  bool probe_toolchain = false;
  bool dry_run = false;
  for (std::size_t i = 0; i < args.size(); ++i) {
    const auto arg = args[i];
    if (arg == "--help") {
      std::println("{}", usage);
      return 0;
    }
    if (auto mode = trace_mode_named(arg)) requested_trace = *mode;
    else if (arg.starts_with("--trace-engine=")) {
      if (!invalid) invalid = unknown_trace_mode(arg);
    }
    else if (arg == "--watch") watch = true;
    else if (arg == "--probe-toolchain") probe_toolchain = true;
    else if (arg == "--dry-run") dry_run = true;
    else if (project_target_option(arg)) {
      const auto resolved = project_target(args, i);
      if (resolved) native_target = *resolved;
      else if (!invalid) invalid = launcher_problem(resolved.error(), "build.invalid_target", "see 'ycxx build --help'");
    } else if (!arg.empty() && !arg.starts_with('-') && target.empty()) target = arg;
    else if (!invalid)
      invalid = launcher_problem(std::format("unexpected argument '{}'", arg), "build.invocation", "see 'ycxx build --help'");
  }
  std::optional<pipeline::Message> trace_warning;
  const TraceMode mode = dry_run ? TraceMode::off
                          : requested_trace ? *requested_trace : trace_mode_from_environment(trace_warning);
  const auto report = [mode](const pipeline::Message& diagnostic) {
    report_launcher(diagnostic, mode, {.plain = false, .colors = compile::diagnostic_terminal()});
  };
  if (trace_warning) report(*trace_warning);
  const auto fail = [mode](std::string_view message, int status) {
    if (mode == TraceMode::json) std::println(std::cerr, R"({{"error":{}}})", trace::json_string(message));
    else std::println(std::cerr, "ycxx: error: {}", message);
    return status;
  };
  if (!invalid && target.empty())
    invalid = launcher_problem("a build target is required", "build.invocation",
                               "list targets with 'ycxx show --targets', or see 'ycxx build --help'");
  if (invalid) {
    report(*invalid);
    return 2;
  }
  if (dry_run && (watch || probe_toolchain || requested_trace))
    return fail("--dry-run cannot be combined with --watch, --probe-toolchain or --trace-engine", 2);

  daemon::ProjectBuildRequest request{.cwd = cwd_now(), .target = std::move(target),
                                      .trace = mode != TraceMode::off,
                                      .trace_values = mode == TraceMode::interactive || mode == TraceMode::json,
                                      .watch = watch, .probe_toolchain = probe_toolchain, .dry_run = dry_run,
                                      .progress = !dry_run && mode == TraceMode::off && live_build_terminal()};
  if (const char* path = std::getenv("PATH")) request.tool_path = path;
  if (native_target) request.target_triple.emplace(native_target->triple);
  if (request.cwd.empty()) return fail("cannot determine the working directory", 1);
  const std::string root = daemon::root_for(std::nullopt, request.cwd);
  if (watch) {
    std::string last_output;
    return watch_builds(root, mode, [&](const WatchRun& run) -> std::expected<WatchAnswer, std::string> {
      request.trace_live = run.browsing;
      const auto started = BuildClock::now();
      BuildLine live(request.progress);
      const auto on_progress = project_progress(live, started);
      auto d = request_daemon<daemon::ProjectBuildDone>(
          root, [&](daemon::Connection& c) { return daemon::request_project_build(c, request, run.trace, on_progress); },
          [](const daemon::Connection&, const daemon::ProjectBuildDone&) {}, run.retry, &run.instance, &run.cut);
      live.clear();
      const auto elapsed = BuildClock::now() - started;
      if (!d) return std::unexpected(std::move(d.error()));
      if (d->status == 0) last_output = d->output;
      std::error_code ec;
      std::string_view previous;
      if (d->status != 0 && !last_output.empty()) {
        const auto status = std::filesystem::symlink_status(last_output, ec);
        if (std::filesystem::is_regular_file(status) &&
            (status.permissions() & std::filesystem::perms::owner_exec) != std::filesystem::perms::none)
          previous = last_output;
      }
      WatchAnswer answer{d->started_at, std::move(d->watched_project), {}};
      if (run.browsing) {
        for (std::size_t i = 0; i < d->diagnostics.size(); ++i) {
          const auto& entry = d->diagnostics[i];
          auto& destination = std::ranges::binary_search(d->tool_stderr_entries, i) ? answer.text : answer.project_diagnostics;
          destination += entry;
          if (!entry.ends_with('\n')) destination += '\n';
        }
        if (d->planning_diagnostic)
          pipeline::render_diagnostic(answer.project_diagnostics, *d->planning_diagnostic, "ycxx", true, false, false);
        answer.project_diagnostics += project_execution_text(*d, false);
        answer.text += project_summary(*d, request.target, elapsed, false, previous) + "\n";
        if (!d->output.empty()) answer.text += d->output;
      } else {
        if (run.output) run.output->finish();
        finish_project(*d, mode, request.target, elapsed, false, previous);
      }
      return answer;
    }, true);
  }
  const auto started = BuildClock::now();
  auto connection = daemon::reach(root, true);
  if (!connection) return fail(std::format("cannot reach the daemon: {}", connection.error()), 1);

  std::optional<TraceOut> traced;
  if (request.trace) traced.emplace(mode);
  BuildLine live(request.progress);
  auto result = daemon::request_project_build(*connection, request, [&](daemon::TraceBatch&& batch) {
    if (traced) traced->batch(std::move(batch));
  }, project_progress(live, started));
  const auto elapsed = BuildClock::now() - started;
  live.clear();
  if (traced) traced->finish();
  if (!result) return fail(result.error().why, 1);
  return finish_project(*result, mode, request.target, elapsed, dry_run);
}

int show(std::span<const std::string_view> args) {
  using ycxx::build::InspectionFormat;
  constexpr std::string_view usage =
      "usage: ycxx show <target> [--target TRIPLE] [--tree | --format=text|json|source|html] [--against FILE]\n"
      "       ycxx show --targets [--format=text|json|html]";
  std::string_view target;
  bool targets = false;
  bool tree = false;
  bool source_format = false;
  const ast::Target* native_target = nullptr;
  InspectionFormat format = InspectionFormat::text;
  std::optional<std::filesystem::path> against;
  for (std::size_t i = 0; i < args.size(); ++i) {
    const auto arg = args[i];
    if (arg == "--help") {
      std::println("{}", usage);
      return 0;
    }
    if (arg == "--targets" && !targets) {
      targets = true;
    } else if (arg == "--tree") {
      tree = true;
    } else if (arg.starts_with("--format=")) {
      const auto named = arg.substr(9);
      if (named == "text") format = InspectionFormat::text;
      else if (named == "json") format = InspectionFormat::json;
      else if (named == "source") {
        format = InspectionFormat::source;
        source_format = true;
      }
      else if (named == "html") format = InspectionFormat::html;
      else {
        std::println(std::cerr, "ycxx: unknown plan format '{}'", named);
        return 2;
      }
    } else if (project_target_option(arg)) {
      const auto resolved = project_target(args, i);
      if (!resolved) {
        std::println(std::cerr, "ycxx: error: {}", resolved.error());
        return 2;
      }
      native_target = *resolved;
    } else if (arg == "--against" && i + 1 < args.size() && !args[i + 1].starts_with('-') && !against) {
      against = std::filesystem::path(args[++i]);
    } else if (!arg.empty() && !arg.starts_with('-') && target.empty()) {
      target = arg;
    } else {
      std::println(std::cerr, "ycxx: unexpected argument '{}'\n{}", arg, usage);
      return 2;
    }
  }
  if (tree && (targets || against || format != InspectionFormat::text)) {
    std::println(std::cerr, "ycxx: --tree requires a target and text output without --against\n{}", usage);
    return 2;
  }
  if (tree) format = InspectionFormat::tree;
  if (targets && (!target.empty() || native_target || against || source_format)) {
    std::println(std::cerr, "ycxx: --targets accepts only --format=text, --format=json, or --format=html\n{}", usage);
    return 2;
  }
  if (!targets && target.empty()) {
    std::println(std::cerr, "{}", usage);
    return 2;
  }
  const auto cwd = cwd_now();
  if (cwd.empty()) {
    std::println(std::cerr, "ycxx: cannot determine the working directory");
    return 1;
  }
  const auto shown = [&] {
    if (targets) return ycxx::build::show_targets(cwd, format);
    std::optional<std::string> tool_path;
    if (const char* path = std::getenv("PATH")) tool_path = path;
    const ycxx::build::RuleToolchain toolchain{
        .executable = daemon::executable_path(), .executable_build = daemon::build_hash(), .path = std::move(tool_path),
    };
    return ycxx::build::show_project(cwd, target, format, toolchain, against, native_target);
  }();
  if (!shown) {
    std::string diagnostic;
    const bool json = format == InspectionFormat::json;
    pipeline::render_diagnostic(diagnostic, shown.error(), "ycxx", true, false, !json && compile::diagnostic_terminal());
    if (json) std::println(std::cerr, R"({{"error":{}}})", trace::json_string(diagnostic));
    else std::cerr << diagnostic;
    return 1;
  }
  std::print("{}", *shown);
  return 0;
}

// `ycxx lsp [--root DIR]`: the editor's language server, which runs in the daemon of DIR's scope
// (default: the working directory's), started if none runs; this process only copies bytes between
// its stdio and the daemon (daemon design §6.4).
int lsp(std::span<const std::string_view> args) {
  memory::disable();  // this process only copies bytes; the daemon counts (#274)
  std::optional<std::string> root;
  for (std::size_t i = 0; i < args.size(); ++i) {
    if (args[i] == "--root" && i + 1 < args.size()) root = std::string(args[++i]);
    else {
      std::println(std::cerr, "ycxx: error: unknown argument '{}' (usage: ycxx lsp [--root DIR])", args[i]);
      return 2;
    }
  }
  auto c = daemon::reach(daemon::root_for(std::nullopt, root ? *root : cwd_now()), true);
  if (!c) {
    std::println(std::cerr, "ycxx: error: cannot reach the daemon: {}", c.error());
    return 1;
  }
  auto status = daemon::tunnel_lsp(*c, 0, 1);
  if (!status) {
    std::println(std::cerr, "ycxx: error: {}", status.error());
    return 1;
  }
  return *status;
}

namespace {

// `ycxx ctl trace` (#245): every request the daemon serves from now on, as a stream on stdout or,
// with `--interactive` on a terminal, a browser that grows as requests come, one node each.
int watch(daemon::Connection& c, bool interactive, bool json) {
  // The browser gets live batches: each request fills in while it runs (#939).
  const bool browsing = interactive && trace::is_terminal(0);
  if (auto ok = daemon::watch_traces(c, interactive || json, browsing); !ok) {
    std::println(std::cerr, "ycxx: {}", ok.error());
    return 1;
  }
  // Times count from the first request seen, on the daemon's clock.
  std::optional<std::uint64_t> base;
  const auto rebase = [&](daemon::TraceBatch& b) {
    if (!base) base = b.started_ns;
    b.started_ns -= std::min(b.started_ns, *base);
    b.ended_ns -= std::min(b.ended_ns, *base);
    trace::rebase(b.events, *base);
  };
  const auto group_of = [](std::uint64_t request) { return (std::uint64_t{1} << 63) | request; };
  if (browsing) {
    trace::Tree tree;
    std::set<std::uint64_t> seen;
    std::uint64_t sent_ns = 0;  // where running cells' times reach (#939), when it came
    auto sent_at = std::chrono::steady_clock::now();
    trace::Feed feed{.fd = c.fd.get(), .pump = [&] {
                       auto b = daemon::next_trace(c);
                       if (!b) {
                         tree.settle();  // what was running when the daemon went never ends
                         return false;
                       }
                       const std::uint64_t sent = b->sent_ns;
                       rebase(*b);
                       if (seen.insert(b->request).second) tree.open_group(group_of(b->request), std::format("#{} {}", b->request, b->label), b->started_ns);
                       if (b->end) {
                         tree.close_group(group_of(b->request), b->ended_ns);
                         tree.set_memory(b->memory);
                       } else if (b->live) {
                         tree.apply(b->events, group_of(b->request));
                         tree.set_memory(b->memory);
                         sent_ns = sent - std::min(sent, *base);
                         sent_at = std::chrono::steady_clock::now();
                       } else {
                         tree.add(b->events, group_of(b->request));
                       }
                       return true;
                     },
                     .source = std::format("daemon of {} (builds of files under it; --root picks another)", c.welcome.root)};
    feed.tick = [&] {
      tree.advance(sent_ns + static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::nanoseconds>(std::chrono::steady_clock::now() - sent_at).count()));
      return true;
    };
    trace::browse(tree, &feed);
    return 0;
  }
  const trace::Style style{!json && trace::colors_for(1), true, json};
  if (json) std::println(R"({{"watching":{},"pid":{}}})", trace::json_string(c.welcome.root), c.welcome.daemon_pid);
  else std::println("ycxx: watching the daemon of {} (pid {}): builds of files under it; ^C to stop", c.welcome.root, c.welcome.daemon_pid);
  std::cout.flush();  // a pipe buffers: whoever reads it knows the watch is attached
  std::map<std::uint64_t, trace::Stream> requests;
  std::uint64_t last = 0;
  while (auto b = daemon::next_trace(c)) {
    rebase(*b);
    auto [it, fresh] = requests.try_emplace(b->request, std::cout, style);
    if (fresh || last != b->request) {
      if (json) std::println(R"({{"request":{},"label":{}}})", b->request, trace::json_string(b->label));
      else it->second.note(std::format("── #{} {}", b->request, b->label));
    }
    last = b->request;
    if (b->end) {
      it->second.summary(b->ended_ns - std::min(b->ended_ns, b->started_ns), b->memory);
      requests.erase(it);
      last = 0;
    } else {
      it->second.batch(b->events);
    }
  }
  // A watcher more than 64 MiB behind is dropped while the daemon lives on.
  const bool alive = static_cast<bool>(daemon::reach(c.welcome.root, false));
  if (json) std::println(R"({{"ended":{}}})", alive ? R"("dropped: this watch fell too far behind")" : R"("the daemon has gone")");
  else if (alive) std::println("ycxx: the daemon dropped this watch: it fell too far behind");
  else std::println("ycxx: the daemon has gone");
  return 0;
}

}  // namespace

// `ycxx ctl status|shutdown|trace [--root DIR]`: asks the daemon of DIR's scope (default: the
// working directory's), never starting one.
int control(std::span<const std::string_view> args) {
  memory::disable();  // the daemon's numbers are the daemon's (#274)
  std::optional<std::string> command, root;
  bool interactive = false, json = false;
  for (std::size_t i = 0; i < args.size(); ++i) {
    if (args[i] == "--root" && i + 1 < args.size()) root = std::string(args[++i]);
    else if (args[i] == "--interactive") interactive = true;
    else if (args[i] == "--json") json = true;
    else if (!command) command = std::string(args[i]);
    else command.reset(), i = args.size();
  }
  if (!command || (*command != "status" && *command != "shutdown" && *command != "trace")) {
    std::println(std::cerr, "usage: ycxx ctl status|shutdown|trace [--root DIR] [--interactive|--json]");
    return 2;
  }
  std::string scope = root ? daemon::real_path(*root).value_or(*root) : daemon::root_for(std::nullopt, cwd_now());
  auto c = daemon::reach(scope, false);
  if (!c) {
    std::println(std::cerr, "ycxx: no daemon for {}: {}", scope, c.error());
    return 1;
  }
  if (*command == "trace") return watch(*c, interactive, json);
  if (*command == "shutdown") {
    auto ok = daemon::request_shutdown(*c);
    if (!ok) std::println(std::cerr, "ycxx: {}", ok.error());
    return ok ? 0 : 1;
  }
  auto s = daemon::request_status(*c);
  if (!s) {
    std::println(std::cerr, "ycxx: {}", s.error());
    return 1;
  }
  // One `name: value` line per field of the status, by reflection.
  // What each kind retains (#274), one line each: `retained_by_kind: Tu 1234567 bytes in 12 cells`.
  template for (constexpr auto m : std::define_static_array(std::meta::nonstatic_data_members_of(^^daemon::Status,
                                                                                                  std::meta::access_context::unchecked()))) {
    if constexpr (std::formattable<typename[:std::meta::type_of(m):], char>) {
      std::println("{}: {}", std::meta::identifier_of(m), s->[:m:]);
    } else {
      for (const daemon::KindRetained& k : s->retained_by_kind)
        std::println("{}: {} {} bytes in {} cells", std::meta::identifier_of(m), k.kind, k.retained, k.values);
    }
  }
  return 0;
}

}  // namespace ycxx::client
