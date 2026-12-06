// Placed diagnostics shared by the compiler, editor, and engine trace: the pipeline's names for
// the ycxx.diagnostics types, for partitions that cannot import :front (back.cppm).
export module ycxx.pipeline:diagnostic;

import std;
import ycxx.diagnostics;

export namespace ycxx::pipeline {

using diagnostics::DiagnosticInsertion;
using diagnostics::DiagnosticNote;
using diagnostics::Message;
using diagnostics::describe_lexical_diagnostic;
using diagnostics::render_diagnostic;

Message unreadable_source_diagnostic(std::string_view path);

}  // namespace ycxx::pipeline
