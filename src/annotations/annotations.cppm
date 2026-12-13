// Annotated spans for rendered L1, L2, and ASM outputs (#3712).
//
// `AnnotatedText` pairs plain UTF-8 rendered text with a sorted table of `SpanAnnotation`
// entries. Each entry attaches a typed payload (source span, IR/ASM node reference, upstream
// origin, tuning decision, codegen metadata, metric, or note) to a `TextSpan` carrying both
// half-open byte offsets `[begin, end)` and 1-based `(line, column)` coordinates.
//
// This is a leaf module: IR, L2, and optimization-unit fingerprints stay positionless, while
// `MachineCode` carries only positionless `CodeOrigin` (PC offset -> L2 node id). Source spans
// and display annotations are materialized lazily when tracing or inspecting.
export module ycxx.annotations;

import std;

export namespace ycxx::annotations {

inline constexpr std::uint32_t no_node = 0xffffffffu;

// Half-open UTF-8 byte range `[begin, end)` in `AnnotatedText::text`, together with 1-based
// line and byte-column coordinates (`end_line`, `end_column` point to the end of the span).
struct TextSpan {
  std::uint32_t begin = 0;
  std::uint32_t end = 0;
  std::uint32_t line = 0;
  std::uint32_t column = 0;
  std::uint32_t end_line = 0;
  std::uint32_t end_column = 0;
  constexpr bool operator==(const TextSpan&) const = default;
};

enum class CodeStage : std::uint8_t { l1, l2, mir, asm_ };
enum class NodeKind : std::uint8_t { func, block, node, value, inst, directive };
enum class NoteSeverity : std::uint8_t { info, hint, warning, error };
enum class CodegenFact : std::uint8_t {
  reg,
  spill,
  reloc,
  call_site,
  frame_row,
  prologue,
  epilogue,
};
enum class MetricUnit : std::uint8_t { count, bytes, cycles, ns, ratio_bps };

// 1. Matching source span (1-based line, byte column; `file` indexes `AnnotatedText::files`).
struct SourceSpanAnnotation {
  std::uint32_t file = 0;
  std::uint32_t line = 0;
  std::uint32_t column = 0;
  std::uint32_t end_line = 0;
  std::uint32_t end_column = 0;
  constexpr bool operator==(const SourceSpanAnnotation&) const = default;
};

// 2. Identifies the IR/ASM entity that this rendered span represents, enabling cross-stage linking.
struct NodeRefAnnotation {
  CodeStage stage = CodeStage::l1;
  NodeKind kind = NodeKind::node;
  std::uint32_t id = 0;
  std::uint32_t pc_begin = 0;
  std::uint32_t pc_end = 0;
  constexpr bool operator==(const NodeRefAnnotation&) const = default;
};

// 3. Links a rendered span to an upstream IR entity it came from (L2 -> L1, ASM -> L2/L1).
struct OriginAnnotation {
  CodeStage from_stage = CodeStage::l1;
  std::uint32_t function_sym = 0;  // index into AnnotatedText::strings (0 = current function)
  std::uint32_t node = 0;
  constexpr bool operator==(const OriginAnnotation&) const = default;
};

// 4. Links a span to a tuning/optimization decision, rule match, or rewrite.
struct TuningAnnotation {
  std::uint32_t decision = 0;  // index into strings (e.g. "divrem", "l2_division")
  std::uint32_t rule = 0;      // index into strings (rule id, or empty)
  std::uint32_t outcome = 0;   // index into strings ("applied", "rejected", ...)
  std::int32_t saved_bytes = 0;
  std::uint32_t group = 0;     // optional non-zero id grouping paired/fused spans
  constexpr bool operator==(const TuningAnnotation&) const = default;
};

// 5. Target lowering / allocation / emission metadata on an ASM/MIR span.
struct CodegenAnnotation {
  CodegenFact fact = CodegenFact::reg;
  std::uint32_t detail = 0;  // index into strings
  std::uint32_t target_offset = 0;
  constexpr bool operator==(const CodegenAnnotation&) const = default;
};

// 6. Quantitative measurement or estimate attached to a span.
struct MetricAnnotation {
  std::uint32_t name = 0;  // index into strings (e.g. "size", "cost")
  std::int64_t value = 0;
  MetricUnit unit = MetricUnit::count;
  constexpr bool operator==(const MetricAnnotation&) const = default;
};

// 7. General-purpose diagnostic, policy, or pass remark attached to a span.
struct NoteAnnotation {
  NoteSeverity severity = NoteSeverity::info;
  std::uint32_t category = 0;  // index into strings (e.g. "legalize", "policy", "tuning")
  std::uint32_t message = 0;   // index into strings
  constexpr bool operator==(const NoteAnnotation&) const = default;
};

using AnnotationPayload = std::variant<
    SourceSpanAnnotation,
    NodeRefAnnotation,
    OriginAnnotation,
    TuningAnnotation,
    CodegenAnnotation,
    MetricAnnotation,
    NoteAnnotation>;

struct SpanAnnotation {
  TextSpan span;
  AnnotationPayload payload;
  constexpr bool operator==(const SpanAnnotation&) const = default;
};

struct AnnotatedText {
  std::string text{};
  std::vector<std::string> files{};
  std::vector<std::string> strings{};  // index 0 is always "" when non-empty
  std::vector<SpanAnnotation> annotations{};
  bool operator==(const AnnotatedText&) const = default;

  bool has_annotations() const noexcept { return !annotations.empty(); }

  std::uint32_t intern_file(std::string_view path) {
    for (std::uint32_t i = 0; i < files.size(); ++i)
      if (files[i] == path) return i;
    files.emplace_back(path);
    return static_cast<std::uint32_t>(files.size() - 1);
  }

  std::uint32_t intern_string(std::string_view s) {
    if (s.empty()) {
      if (strings.empty()) strings.emplace_back();
      return 0;
    }
    if (strings.empty()) strings.emplace_back();
    for (std::uint32_t i = 1; i < strings.size(); ++i)
      if (strings[i] == s) return i;
    strings.emplace_back(s);
    return static_cast<std::uint32_t>(strings.size() - 1);
  }

  std::string_view file_at(std::uint32_t idx) const noexcept {
    return idx < files.size() ? std::string_view(files[idx]) : std::string_view{};
  }

  std::string_view string_at(std::uint32_t idx) const noexcept {
    return idx < strings.size() ? std::string_view(strings[idx]) : std::string_view{};
  }

  void add(TextSpan span, AnnotationPayload payload) {
    annotations.push_back({span, std::move(payload)});
  }

  void sort() {
    std::ranges::stable_sort(annotations, [](const SpanAnnotation& a, const SpanAnnotation& b) {
      return std::tuple(a.span.begin, a.span.end, a.payload.index()) <
             std::tuple(b.span.begin, b.span.end, b.payload.index());
    });
  }
};

// Positionless PC-offset -> L2 NodeId run-length entry stored on `MachineCode`.
// Entries are sorted by ascending `offset`; an entry covers `[offset, next.offset)`.
struct CodeOrigin {
  std::uint32_t offset = 0;
  std::uint32_t node = no_node;
  constexpr bool operator==(const CodeOrigin&) const = default;
};

inline void push_code_origin(std::vector<CodeOrigin>& origins, std::uint32_t offset, std::uint32_t node) {
  if (!origins.empty() && origins.back().offset == offset) {
    origins.back().node = node;
    return;
  }
  if (!origins.empty() && origins.back().node == node) return;
  origins.push_back({offset, node});
}

inline std::uint32_t origin_at(std::span<const CodeOrigin> origins, std::uint32_t offset) noexcept {
  if (origins.empty()) return no_node;
  const auto it = std::ranges::upper_bound(origins, offset, {}, &CodeOrigin::offset);
  if (it == origins.begin()) return no_node;
  return std::prev(it)->node;
}

// Lightweight span record emitted by printers and disassemblers when a sink is provided.
struct RecordedSpan {
  TextSpan span;
  NodeKind kind = NodeKind::node;
  std::uint32_t id = 0;        // NodeId, BlockId, or instruction index
  std::uint32_t pc_begin = 0;  // ASM byte offset start
  std::uint32_t pc_end = 0;    // ASM byte offset end
  constexpr bool operator==(const RecordedSpan&) const = default;
};

// Incremental 1-based line/column tracker over an output string being appended to.
class SpanTracker {
 public:
  void advance(std::string_view text, std::size_t to) noexcept {
    while (pos_ < to && pos_ < text.size()) {
      if (text[pos_] == '\n') {
        ++line_;
        col_ = 1;
      } else {
        ++col_;
      }
      ++pos_;
    }
  }

  TextSpan mark_begin(std::string_view text) noexcept {
    advance(text, text.size());
    return TextSpan{static_cast<std::uint32_t>(pos_), static_cast<std::uint32_t>(pos_), line_, col_, line_, col_};
  }

  void mark_end(TextSpan& span, std::string_view text, std::size_t end_pos) noexcept {
    advance(text, end_pos);
    span.end = static_cast<std::uint32_t>(pos_);
    span.end_line = line_;
    span.end_column = col_;
  }

 private:
  std::size_t pos_ = 0;
  std::uint32_t line_ = 1;
  std::uint32_t col_ = 1;
};

// Recompute 1-based line/column coordinates for spans whose byte offsets shifted (e.g. after a prefix edit).
inline void recompute_line_columns(std::string_view text, std::span<SpanAnnotation> annotations) {
  std::vector<std::uint32_t> line_starts{0};
  for (std::size_t i = 0; i < text.size(); ++i)
    if (text[i] == '\n') line_starts.push_back(static_cast<std::uint32_t>(i + 1));
  const auto lc = [&](std::uint32_t offset) -> std::pair<std::uint32_t, std::uint32_t> {
    const auto it = std::ranges::upper_bound(line_starts, offset);
    const std::size_t idx = it == line_starts.begin() ? 0 : static_cast<std::size_t>(it - line_starts.begin() - 1);
    return {static_cast<std::uint32_t>(idx + 1), offset - line_starts[idx] + 1};
  };
  for (SpanAnnotation& a : annotations) {
    auto [sl, sc] = lc(a.span.begin);
    auto [el, ec] = lc(a.span.end);
    a.span.line = sl;
    a.span.column = sc;
    a.span.end_line = el;
    a.span.end_column = ec;
  }
}

constexpr std::string_view stage_name(CodeStage s) noexcept {
  switch (s) {
    case CodeStage::l1: return "l1";
    case CodeStage::l2: return "l2";
    case CodeStage::mir: return "mir";
    case CodeStage::asm_: return "asm";
  }
  return "?";
}

constexpr std::string_view node_kind_name(NodeKind k) noexcept {
  switch (k) {
    case NodeKind::func: return "func";
    case NodeKind::block: return "block";
    case NodeKind::node: return "node";
    case NodeKind::value: return "value";
    case NodeKind::inst: return "inst";
    case NodeKind::directive: return "directive";
  }
  return "?";
}

constexpr std::string_view severity_name(NoteSeverity s) noexcept {
  switch (s) {
    case NoteSeverity::info: return "info";
    case NoteSeverity::hint: return "hint";
    case NoteSeverity::warning: return "warning";
    case NoteSeverity::error: return "error";
  }
  return "?";
}

constexpr std::string_view codegen_fact_name(CodegenFact f) noexcept {
  switch (f) {
    case CodegenFact::reg: return "reg";
    case CodegenFact::spill: return "spill";
    case CodegenFact::reloc: return "reloc";
    case CodegenFact::call_site: return "call_site";
    case CodegenFact::frame_row: return "frame_row";
    case CodegenFact::prologue: return "prologue";
    case CodegenFact::epilogue: return "epilogue";
  }
  return "?";
}

constexpr std::string_view metric_unit_name(MetricUnit u) noexcept {
  switch (u) {
    case MetricUnit::count: return "count";
    case MetricUnit::bytes: return "bytes";
    case MetricUnit::cycles: return "cycles";
    case MetricUnit::ns: return "ns";
    case MetricUnit::ratio_bps: return "ratio_bps";
  }
  return "?";
}

constexpr std::string_view payload_kind_name(const AnnotationPayload& p) noexcept {
  switch (p.index()) {
    case 0: return "source_span";
    case 1: return "node_ref";
    case 2: return "origin";
    case 3: return "tuning";
    case 4: return "codegen";
    case 5: return "metric";
    case 6: return "note";
    default: return "?";
  }
}

}  // namespace ycxx::annotations
