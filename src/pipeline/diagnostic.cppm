// Placed diagnostics shared by the compiler, editor, and engine trace.
export module ycxx.pipeline:diagnostic;

import std;
import ycxx.engine;
import ycxx.lex;
import :lines;

export namespace ycxx::pipeline {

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

  void append_trace_error(std::string& out, const engine::Tracer* tracer) const;
};

// Both the command line and the engine trace use this text layout. The trace stores plain text
// so that streamed JSON and the interactive view can choose their own presentation.
void render_diagnostic(std::string& out, const Message& m, std::string_view fallback,
                       bool error, bool plain, bool colors);
Message unreadable_source_diagnostic(std::string_view path);

}  // namespace ycxx::pipeline
