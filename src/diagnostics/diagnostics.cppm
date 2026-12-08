// Source excerpts and placed diagnostics shared by the preprocessor, compiler, and clients.
export module ycxx.diagnostics;

import std;
import ycxx.engine;
import ycxx.lex;

export namespace ycxx::diagnostics {

std::vector<std::uint32_t> line_starts(std::string_view text);

struct LineColumn {
  std::uint32_t line = 1;    // from 1
  std::uint32_t column = 1;  // from 1, in bytes
  bool operator==(const LineColumn&) const = default;
};

class LineTable {
 public:
  // Lines end at LF, CR LF or a lone CR ([lex.phases]/1 maps both to new-lines).
  explicit LineTable(std::string_view text) : size_(static_cast<std::uint32_t>(text.size())), starts_(line_starts(text)) {}

  // An offset past the end is the end of the file.
  LineColumn line_column(std::uint32_t offset) const {
    offset = std::min(offset, size_);
    auto it = std::ranges::upper_bound(starts_, offset);
    auto line = static_cast<std::uint32_t>(it - starts_.begin());
    return {line, offset - starts_[line - 1] + 1};
  }
  std::uint32_t start_of(std::uint32_t line) const { return starts_[line - 1]; }

  // The byte offset of a 1-based line and byte column, clamped to the text: the inverse of
  // `line_column`.
  std::uint32_t offset_of(std::uint32_t line, std::uint32_t column) const {
    const auto l = std::clamp<std::size_t>(line, 1, starts_.size()) - 1;
    return std::min(size_, starts_[l] + (column ? column - 1 : 0));
  }

 private:
  std::uint32_t size_;
  std::vector<std::uint32_t> starts_;  // the offset each line starts at
};

// A half-open range in the physical source, with 1-based byte columns. `excerpt` is the first
// line of the range from the same snapshot. Only reversible token mappings can carry edits.
struct DiagnosticSource {
  std::string file;
  LineColumn first, end;
  std::string excerpt;
  std::uint32_t first_utf16 = 0, end_utf16 = 0;
  bool editable = false;
  bool operator==(const DiagnosticSource&) const = default;
};

// A source snapshot shared by the preprocessing and translation-unit diagnostic paths.
class DiagnosticFile {
 public:
  DiagnosticFile(std::string name, std::string text, bool original)
      : name_(std::move(name)), text_(std::move(text)), lines_(text_), original_(original) {}

  const std::string& name() const { return name_; }
  LineColumn at(std::uint32_t offset) const { return lines_.line_column(offset); }
  std::optional<DiagnosticSource> range(std::uint32_t first, std::uint32_t last, bool written);

 private:
  std::string name_;
  std::string text_;
  LineTable lines_;
  bool original_;
  std::optional<std::map<std::uint32_t, std::uint32_t>> token_ends_;
};

struct DiagnosticNote {
  std::string text;
  std::optional<DiagnosticSource> source = std::nullopt;
  bool operator==(const DiagnosticNote&) const = default;
};

struct DiagnosticInsertion {
  std::string file;
  LineColumn at;
  std::uint32_t utf16_column;
  std::string text;
  bool operator==(const DiagnosticInsertion&) const = default;
};

// A placed diagnostic. The legacy position remains the first-line anchor.
struct Message {
  std::optional<std::uint32_t> offset;
  bool error = true;
  std::string text;
  std::string where;  // file:line:column, or the tool name for file-level errors
  // The region token it is at or before: messages are in this order, across files.
  std::uint32_t token = 0;
  lex::Warning warning = lex::Warning::uncontrolled;
  std::optional<DiagnosticSource> source = std::nullopt;
  std::vector<DiagnosticNote> notes{};
  std::optional<DiagnosticInsertion> insertion = std::nullopt;
  std::string code{};
  std::string clause{};
  std::string help{};
  std::string documentation_url{};

  void append_trace_error(std::string& out, const engine::Tracer* tracer) const;
  void append_trace_warning(std::string& out, const engine::Tracer& tracer) const;
};

// Both the command line and the engine trace use this text layout. The trace stores plain text
// so that streamed JSON and the interactive view can choose their own presentation.
void render_diagnostic(std::string& out, const Message& m, std::string_view fallback,
                       bool error, bool plain, bool colors);
void describe_lexical_diagnostic(Message& m, lex::LexDiag kind);
// A single line of diagnostic text with control characters and invalid UTF-8 shown visibly.
std::string display_diagnostic_text(std::string_view text);

enum class CxxSymbolFormat { elf, macho };

std::optional<std::string> demangle_cxx_symbol(std::string_view symbol, CxxSymbolFormat format);
std::optional<std::string> demangle_cxx_type(std::string_view encoded_type);
std::string linker_symbol_text(std::string_view symbol, CxxSymbolFormat format);

}  // namespace ycxx::diagnostics
