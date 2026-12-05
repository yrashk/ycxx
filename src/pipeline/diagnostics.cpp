// One text layout for terminal diagnostics and trace details. Source placement lives in :lines.
module;
#include <locale.h>
#include <wchar.h>
module ycxx.pipeline;

import std;
import ycxx.engine;
import ycxx.lex;

namespace ycxx::pipeline {
namespace {

// Use a UTF-8 width table even when the compiler was started in the C locale. Setting
// a thread's locale for this calculation leaves other workers and compiler inputs alone.
std::size_t character_columns(char32_t c) {
  if (c < 127) return 1;
  static const locale_t utf8 = [] {
    if (auto locale = ::newlocale(LC_CTYPE_MASK, "C.UTF-8", nullptr)) return locale;
    return ::newlocale(LC_CTYPE_MASK, "en_US.UTF-8", nullptr);
  }();
  if (!utf8) return 1;
  const auto previous = ::uselocale(utf8);
  if (!previous) return 1;
  const auto width = ::wcwidth(static_cast<wchar_t>(c));
  ::uselocale(previous);
  return width < 0 ? 1u : static_cast<std::size_t>(width);
}

// Renders excerpts from the input snapshot. Expand tabs after removing the gutter from the
// calculation, and display control bytes visibly so source text cannot change terminal state.
void excerpt(std::string& out, const pipeline::DiagnosticSource& source, std::string_view color) {
  const std::string_view raw = source.excerpt;
  const auto first = std::min<std::size_t>(source.first.column - 1, raw.size());
  const auto end = source.end.line == source.first.line
      ? std::min<std::size_t>(source.end.column - 1, raw.size()) : raw.size();
  std::string line;
  std::size_t display = 0, first_column = 0, end_column = 0;
  for (std::size_t i = 0; i <= raw.size();) {
    if (i <= first) first_column = display;
    if (i <= end) end_column = display;
    if (i == raw.size()) break;
    const auto ch = lex::unicode::decode_utf8(raw.substr(i));
    const auto c = ch ? ch->c : 0xfffd;
    if (c == '\t') {
      auto width = 8 - display % 8;
      line.append(width, ' ');
      display += width;
    } else if (c < 32 || (c >= 127 && c < 160) || c == 0x061c || (c >= 0x200e && c <= 0x200f) ||
               (c >= 0x2028 && c <= 0x202e) || (c >= 0x2066 && c <= 0x2069) || !ch) {
      const auto escaped = ch ? std::format("\\u{{{:x}}}", static_cast<std::uint32_t>(c)) : std::string("?");
      line += escaped;
      display += escaped.size();
    } else {
      line += raw.substr(i, ch->length);
      display += character_columns(c);
    }
    i += ch ? ch->length : 1;
  }
  const std::string number = std::to_string(source.first.line);
  std::format_to(std::back_inserter(out), "  {} | {}\n  {} | ", number, line, std::string(number.size(), ' '));
  out.append(first_column, ' ');
  out += color;
  out += '^';
  if (end_column > first_column + 1) out.append(end_column - first_column - 1, '~');
  if (!color.empty()) out += "\x1b[0m";
  if (source.end.line != source.first.line) out += " …";
  out += '\n';
}

}  // namespace

Message unreadable_source_diagnostic(std::string_view path) {
  return {.offset = std::nullopt, .text = std::format("cannot read '{}'", path),
          .where = "ycxx", .code = "driver.unreadable_source"};
}

void describe_lexical_diagnostic(Message& m, lex::LexDiag kind) {
  if (kind == lex::LexDiag::multichar) {
    m.code = "lex.multichar";
    m.clause = "lex.ccon";
    m.help = "use a string literal for text, or spell out the integer value if that is what you intend";
  } else if (kind == lex::LexDiag::too_few_arguments || kind == lex::LexDiag::too_many_arguments) {
    m.code = "pp.macro_arity";
    m.clause = "cpp.replace.general";
  }
}

void render_diagnostic(std::string& out, const Message& m, std::string_view fallback,
                       bool error, bool plain, bool colors) {
  const auto color = [&](std::string_view style) { return colors ? style : std::string_view{}; };
  const auto reset = [&] { return color("\x1b[0m"); };
  const std::string_view primary = color(error ? "\x1b[1;31m" : "\x1b[1;33m");
  const std::string_view related = color("\x1b[1;36m");
  const auto where = m.where.empty() ? fallback : std::string_view(m.where);
  std::format_to(std::back_inserter(out), "{}: {}{}{}: {}\n",
                 where, primary, error ? "error" : "warning", reset(), m.text);
  if (plain) return;
  if (m.source) excerpt(out, *m.source, primary);
  for (std::size_t i = 0; i < m.notes.size(); ++i) {
    const auto& note = m.notes[i];
    if (note.source) {
      const auto& src = *note.source;
      std::format_to(std::back_inserter(out), "{}:{}:{}: ", src.file, src.first.line, src.first.column);
    }
    std::format_to(std::back_inserter(out), "{}note{}: {}\n", related, reset(), note.text);
    if (!note.source) continue;
    if (m.source && *note.source == *m.source) continue;
    if (i + 1 < m.notes.size()) {
      const auto& next = m.notes[i + 1].source;
      if (next && *note.source == *next) continue;
    }
    excerpt(out, *note.source, related);
  }
  const std::string_view help = color("\x1b[1;32m");
  if (!m.help.empty())
    std::format_to(std::back_inserter(out), "{}help{}: {}\n", help, reset(), m.help);
  if (m.insertion) {
    const auto& edit = *m.insertion;
    std::format_to(std::back_inserter(out), "{}help{}: insert '{}' at {}:{}:{}\n",
                   help, reset(), edit.text, edit.file, edit.at.line, edit.at.column);
  }
  if (!m.clause.empty())
    std::format_to(std::back_inserter(out), "see: C++ working draft [{}] (https://eel.is/c++draft/{})\n", m.clause, m.clause);
}

void Message::append_trace_error(std::string& out, const engine::Tracer* tracer) const {
  if (error || (tracer && tracer->promotes_warning(std::to_underlying(warning))))
    render_diagnostic(out, *this, "ycxx", true, false, false);
}

}  // namespace ycxx::pipeline
