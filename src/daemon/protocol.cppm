// The client–daemon protocol (daemon design §3): length-prefixed frames over a Unix socket, each a
// little-endian u32 body length, a u16 kind and the body serialized by the engine's reflection
// serializer. Client and daemon are the same binary, so there is no cross-version compatibility;
// the handshake checks the build and schema hashes, and the reader never trusts its input.
export module ycxx.daemon:protocol;

import std;
import ycxx.build.project;
import ycxx.engine;
import ycxx.compile;
import ycxx.pipeline;
import ycxx.trace;
import :posix;

export namespace ycxx::daemon {

enum class Kind : std::uint16_t { hello = 1, welcome, compile, done, status, status_reply, shutdown, bye, lsp, refused, trace, watch,
                                  await_change, changed, watching, project_build, project_build_done, project_build_progress };
inline constexpr Kind last_kind = Kind::project_build_progress;

struct Hello {
  std::uint64_t build_hash = 0;
  Fp128 schema_hash;
  std::uint32_t uid = 0;
  std::int64_t pid = 0;
};
struct Welcome {
  std::int64_t daemon_pid = 0;
  std::string root;
  std::uint64_t instance = 0;  // this daemon's start, unlike a pid never reused (`--watch`, #245)
};
// A request the daemon will not serve, and why; the client then runs it in-process (§7.1).
struct Refused {
  std::string reason;
};
// `lsp{}` (§6.4) is answered by an empty `lsp`. From then on the editor's bytes reach the daemon as
// they are, and the daemon's reach the client in `lsp` frames of `LspOut`, the last of which ends
// the session with the exit status LSP prescribes.
struct LspRequest {};
struct LspOut {
  std::string bytes;
  bool end = false;
  std::int32_t exit_status = 0;
};
// A request's engine events (#245), a complete subtree per batch (`trace::Collector`): to the
// client of a `compile` that asked, before its `done`, and to every watcher. A request's last
// batch has no events and `end` set. Live (#939), for a client or watcher that asked: what came
// since the last batch (`trace::Live`), frames' starts included, in the order it came, sent on the
// request's tick while it runs.
struct TraceBatch {
  std::uint64_t request = 0;      // the daemon's number for the request
  std::string label;              // what it is: `cxx a.cpp -o a`, `lsp a.cpp`
  std::uint64_t started_ns = 0;   // its start, on the events' clock (the daemon's)
  std::vector<trace::Event> events;
  bool end = false;
  std::uint64_t ended_ns = 0;     // with `end`
  trace::BuildMemory memory;      // with `end`: the process's bytes then, and their peak meanwhile (#274); live, so far
  bool live = false;              // events as they came, not subtrees
  std::uint64_t sent_ns = 0;      // live: when it was sent, on the events' clock (where running cells' times reach)
};
// `watch{values}` (#245) attaches to the daemon: answered by an empty `watch`, then a `trace`
// frame for each batch of every request it serves, until either end closes the connection.
// `live`: its batches are live ones (#939).
struct WatchRequest {
  bool values = false;
  bool live = false;
};
struct WatchAck {};
// `await_change` (`ycxx cxx --watch`, #245) is answered by `changed` once the file table's revision
// is past `since`: a batch changed a file some build read, whichever request applied it. Another
// daemon's build is answered at once (its revisions are not comparable); with no answered build,
// the wait starts from now. The connection closes unanswered when the daemon stops.
struct WatchedProject {
  std::string cwd;
  std::string target;
  Fp128 stamp;
  std::optional<std::string> tool_path = std::nullopt;
  std::optional<std::string> target_triple = std::nullopt;  // canonical explicit target, or the host default
};
struct AwaitChange {
  std::uint64_t since = 0;     // the revision the last build started from (`Report::started_at`)
  std::uint64_t instance = 0;  // the daemon that answered it (`Welcome::instance`); 0: none did
  std::optional<WatchedProject> project = std::nullopt;
};
struct Changed {
  std::uint64_t revisions = 0;  // batches applied since; 0 when another daemon answered
};
// Sent first by an `await_change` that waits: the files whose change would answer it.
struct WatchedFiles {
  std::vector<std::string> paths;  // absolute, existing files builds have read
};
struct ProjectBuildRequest {
  std::string cwd;
  std::string target;
  bool trace = false;
  bool trace_values = false;
  bool watch = false;
  bool probe_toolchain = false;
  bool trace_live = false;
  // The invoking client's PATH. An empty value is one component relative to cwd.
  std::optional<std::string> tool_path = std::nullopt;
  std::optional<std::string> target_triple = std::nullopt;  // canonical explicit target, or the host default
  bool dry_run = false;
  bool progress = false;
};
struct ProjectBuildProgress {
  build::BuildPhase phase = build::BuildPhase::checking;
};
struct ProjectBuildDone {
  int status = 0;
  std::string output;
  std::vector<std::string> diagnostics;
  std::size_t actions_executed = 0;
  std::uint64_t started_at = 0;
  std::optional<WatchedProject> watched_project = std::nullopt;
  std::optional<pipeline::Message> planning_diagnostic = std::nullopt;
  std::optional<pipeline::Message> execution_diagnostic = std::nullopt;
  bool queries_executed = false;
  bool outputs_published = false;
  std::string preview = {};
  // Indices of successful tool stderr in the legacy diagnostics array.
  std::vector<std::size_t> tool_stderr_entries = {};
  std::vector<pipeline::Message> link_diagnostics = {};
};
struct StatusRequest {};
struct ShutdownRequest {};
struct Bye {};

// What one query kind's cells retain (#274).
struct KindRetained {
  std::string kind;
  std::int64_t retained = 0;
  std::uint64_t values = 0;  // cells holding a value
};

// The daemon's state and totals (§8.1), for `ycxx ctl status`.
struct Status {
  std::int64_t pid = 0;
  std::string root;
  std::string socket;
  std::uint64_t revision = 0;
  std::uint64_t requests = 0;   // compile requests answered
  std::uint64_t cancelled = 0;  // stopped by a client's hang-up
  std::uint64_t restarts = 0;
  std::uint64_t live = 0;  // compile requests in flight or waiting
  std::uint64_t peak_running = 0;  // the most requests whose roots were in the engine at once
  std::uint64_t entries = 0;   // file-table entries
  std::uint64_t batches = 0;   // batches applied
  std::uint64_t inputs_changed = 0;
  std::uint64_t rescans = 0;   // full rescans (§5.4)
  std::uint64_t cookie_timeouts = 0;
  std::uint64_t regions_computed = 0;
  std::uint64_t regions_reused = 0;
  std::uint64_t executed = 0;       // engine cells executed and validated, in all requests
  std::uint64_t validated = 0;
  std::uint64_t last_executed = 0;  // in the last request answered
  std::uint64_t diagnoses = 0;      // editor-view checks for LSP sessions (§6.4)
  std::string watcher;           // "fsevents", "inotify", or why there is none
  std::uint64_t unwatched = 0;   // directories stat-checked per request instead (§5.5)
  std::uint64_t quantum_ms = 0;  // the admission quantum now (§4.2)
  std::uint64_t idle_exit_s = 0;
  std::uint64_t threads = 0;     // the session's pool (YCXX_THREADS)
  // Memory (#274), in bytes: allocated now, the high-water mark, allocated ever and how many
  // allocations; what the engine's cells retain, and the rest of what is allocated now (the
  // engine's tables, the session's state, what no cell's run allocated); per kind, most first.
  std::int64_t memory_current = 0;
  std::int64_t memory_peak = 0;
  std::uint64_t memory_allocated = 0;
  std::uint64_t allocations = 0;
  std::int64_t memory_retained = 0;
  std::int64_t memory_unattributed = 0;
  std::vector<KindRetained> retained_by_kind;
};

// The schema hash of the messages, derived by reflection (§3.1).
inline constexpr Fp128 schema_hash = [] {
  Hasher h;
  engine::fold_schema<Hello>(h);
  engine::fold_schema<Welcome>(h);
  engine::fold_schema<Refused>(h);
  engine::fold_schema<LspOut>(h);
  engine::fold_schema<Status>(h);
  engine::fold_schema<compile::Request>(h);
  engine::fold_schema<compile::Done>(h);
  engine::fold_schema<TraceBatch>(h);
  engine::fold_schema<ProjectBuildRequest>(h);
  engine::fold_schema<ProjectBuildDone>(h);
  engine::fold_schema<ProjectBuildProgress>(h);
  engine::fold_schema<WatchRequest>(h);
  engine::fold_schema<AwaitChange>(h);
  engine::fold_schema<Changed>(h);
  engine::fold_schema<WatchedFiles>(h);
  return h.finish();
}();

inline constexpr std::uint32_t max_frame = 1u << 30;

struct Frame {
  Kind kind{};
  std::vector<std::byte> body;
};

std::vector<std::byte> encode_frame(Kind kind, std::span<const std::byte> body) {
  engine::Sink s;
  s.uint(static_cast<std::uint32_t>(body.size()));
  s.uint(std::to_underlying(kind));
  s.raw(body);
  auto b = s.bytes();
  return {b.begin(), b.end()};
}

template <class T>
bool send(int fd, Kind kind, const T& v) {
  engine::Sink body;
  engine::serialize(body, v);
  return write_all(fd, encode_frame(kind, body.bytes()));
}

// One frame, or why not: end of file before a frame, a short frame, or an impossible length.
std::expected<Frame, std::string> receive(int fd) {
  std::array<std::byte, 6> head{};
  if (!read_exact(fd, head)) return std::unexpected("connection closed");
  engine::Source h(head);
  auto len = h.uint<std::uint32_t>();
  auto kind = h.uint<std::uint16_t>();
  if (len > max_frame) return std::unexpected("frame too large");
  if (kind < std::to_underlying(Kind::hello) || kind > std::to_underlying(last_kind)) return std::unexpected("unknown message kind");
  Frame f{static_cast<Kind>(kind), std::vector<std::byte>(len)};
  if (!read_exact(fd, f.body)) return std::unexpected("connection closed in a frame");
  return f;
}

// The body as a T: the whole body, read without error, or nothing.
template <class T>
std::optional<T> decode(const Frame& f) {
  engine::Source in(f.body);
  T v = engine::deserialize<T>(in);
  if (in.failed() || !in.done()) return std::nullopt;
  return v;
}

}  // namespace ycxx::daemon
