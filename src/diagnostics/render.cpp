// One text layout for terminal diagnostics and engine trace details.
module;
#include <locale.h>
#include <wchar.h>
module ycxx.diagnostics;

import std;
import ycxx.engine;
import ycxx.lex;

// The host's Itanium C++ ABI demangler (https://itanium-cxx-abi.github.io/cxx-abi/abi.html#demangler).
extern "C" char* __cxa_demangle(const char*, char*, std::size_t*, int*);

namespace ycxx::diagnostics {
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
void excerpt(std::string& out, const DiagnosticSource& source, std::string_view color) {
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

// Line starts of a file's physical text: after LF, CR LF and a lone CR.
std::vector<std::uint32_t> line_starts(std::string_view text) {
  std::vector<std::uint32_t> starts{0};
  for (std::size_t i = 0; i < text.size(); ++i) {
    if (text[i] == '\n' || (text[i] == '\r' && (i + 1 == text.size() || text[i + 1] != '\n')))
      starts.push_back(static_cast<std::uint32_t>(i + 1));
  }
  return starts;
}

std::optional<DiagnosticSource> DiagnosticFile::range(std::uint32_t first, std::uint32_t last, bool written) {
  if (!original_ || first > text_.size()) return std::nullopt;
  if (!token_ends_) {
    auto& ends = token_ends_.emplace();
    lex::Tables tables;
    std::vector<lex::LexDiagnostic> ignored;
    const lex::Source source(text_, ignored);
    lex::Lexer lexer(source, tables, ignored);
    bool directive = false;
    bool header_operand = false;
    for (auto token = lexer.next(); token.tok.kind != lex::Tk::eof;
         token = header_operand ? lexer.next_header_name() : lexer.next()) {
      ends.emplace(source.physical(token.begin), source.physical(token.end - 1) + 1);
      const bool starts_line = token.tok.has(lex::tok_flag::line_start);
      header_operand = false;
      if (directive && !starts_line && token.tok.kind == lex::Tk::identifier) {
        const auto& name = tables.names[token.tok.payload];
        header_operand = name == "include" || name == "include_next";
      }
      directive = starts_line && token.tok.kind == lex::Tk::hash;
    }
  }
  const auto begin = token_ends_->find(first);
  const auto end = token_ends_->find(last);
  const LineColumn a = at(first);
  const LineColumn b = end == token_ends_->end() ? a : at(end->second);
  const auto line_start = lines_.start_of(a.line);
  const auto line_end = text_.find_first_of("\r\n", line_start);
  const auto utf16 = [&](LineColumn at) {
    std::string_view prefix(text_);
    prefix = prefix.substr(lines_.start_of(at.line), at.column - 1);
    std::uint32_t units = 0;
    while (!prefix.empty()) {
      const auto ch = lex::unicode::decode_utf8(prefix);
      units += ch && ch->c > 0xffff ? 2 : 1;
      prefix.remove_prefix(ch ? ch->length : 1);
    }
    return units;
  };
  return DiagnosticSource{name_, a, b, text_.substr(line_start, line_end - line_start), utf16(a), utf16(b),
                          written && begin != token_ends_->end() && end != token_ends_->end()};
}

void describe_lexical_diagnostic(Message& m, lex::LexDiag kind) {
  if (kind == lex::LexDiag::multichar) {
    m.code = "lex.multichar";
    m.clause = "lex.ccon";
    m.help = "use a string literal for text, or spell out the integer value if that is what you intend";
  } else if (kind == lex::LexDiag::c_double_underflow_gcc || kind == lex::LexDiag::c_double_underflow_clang) {
    m.code = "literal.float_underflow";
    m.help = "use a larger magnitude if the value must stay nonzero, or spell zero directly if that is what you intend";
  } else if (kind == lex::LexDiag::float_out_of_range || kind == lex::LexDiag::c_double_overflow) {
    m.code = "literal.float_overflow";
    if (kind == lex::LexDiag::float_out_of_range) m.clause = "lex.fcon";
    m.help = "use a smaller magnitude or choose a literal type with a wider range on this target";
  } else if (kind == lex::LexDiag::cond_float_out_of_range) {
    m.code = "pp.float_operand_overflow";
    m.help = "use an integer expression in this directive";
  } else if (kind == lex::LexDiag::cond_c23_evaluated_comma ||
             kind == lex::LexDiag::cond_c23_evaluated_comma_extension) {
    m.code = "pp.c23_evaluated_comma";
  } else if (kind == lex::LexDiag::c23_macro_name_spacing) {
    m.code = "pp.c23_macro_name_spacing";
  } else if (kind == lex::LexDiag::global_module_text) {
    m.code = "pp.global_module_text";
    m.clause = "cpp.pre";
  } else if (kind == lex::LexDiag::module_import_inclusion) {
    m.code = "pp.module_import_inclusion";
    m.clause = "cpp.import";
  } else if (kind == lex::LexDiag::include_not_found) {
    m.code = "pp.include_not_found";
    m.clause = "cpp.include";
    m.help = "check the header name and file permissions. If the build omits its directory, add it with -I";
  } else if (kind == lex::LexDiag::include_absolute_not_readable) {
    m.code = "pp.include_absolute_not_readable";
    m.clause = "cpp.include";
    m.help = "check that this absolute path names a readable file";
  } else if (kind == lex::LexDiag::include_next_not_found) {
    m.code = "pp.include_next_not_found";
    m.help = "check the include directory order and make the next copy of the header available";
  } else if (kind == lex::LexDiag::pragma_once_in_main) {
    m.code = "pp.pragma_once_in_main";
    m.help = "remove it if this file is never included. It takes effect when another file includes it";
  } else if (kind == lex::LexDiag::too_few_arguments || kind == lex::LexDiag::too_many_arguments) {
    m.code = "pp.macro_arity";
    m.clause = "cpp.replace.general";
  }
}

std::string display_diagnostic_text(std::string_view text) {
  std::string result;
  while (!text.empty()) {
    const auto character = lex::unicode::decode_utf8(text);
    if (!character) {
      std::format_to(std::back_inserter(result), "\\x{:02x}", static_cast<unsigned char>(text.front()));
      text.remove_prefix(1);
      continue;
    }
    const auto c = character->c;
    if (c < 32 || (c >= 127 && c < 160) || c == 0x061c || (c >= 0x200e && c <= 0x200f) ||
        (c >= 0x2028 && c <= 0x202e) || (c >= 0x2066 && c <= 0x2069))
      std::format_to(std::back_inserter(result), "\\u{{{:x}}}", static_cast<std::uint32_t>(c));
    else
      result += text.substr(0, character->length);
    text.remove_prefix(character->length);
  }
  return result;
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
      std::format_to(std::back_inserter(out), "{}:{}:{}: ", display_diagnostic_text(src.file), src.first.line,
                     src.first.column);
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
                   help, reset(), edit.text, display_diagnostic_text(edit.file), edit.at.line, edit.at.column);
  }
  if (!m.clause.empty())
    std::format_to(std::back_inserter(out), "see: C++ working draft [{}] (https://eel.is/c++draft/{})\n", m.clause, m.clause);
  if (!m.documentation_url.empty())
    std::format_to(std::back_inserter(out), "see: {}\n", m.documentation_url);
}

void Message::append_trace_error(std::string& out, const engine::Tracer* tracer) const {
  if (error || (tracer && tracer->promotes_warning(std::to_underlying(warning))))
    render_diagnostic(out, *this, "ycxx", true, false, false);
}

void Message::append_trace_warning(std::string& out, const engine::Tracer& tracer) const {
  if (!error && tracer.shows_warning(std::to_underlying(warning)))
    render_diagnostic(out, *this, "ycxx", false, false, false);
}

static std::optional<std::string> demangle_itanium(std::string_view encoding) {
  if (encoding.empty() || encoding.contains('\0')) return std::nullopt;
  const std::string name(encoding);
  std::unique_ptr<char, decltype(&std::free)> decoded(
      __cxa_demangle(name.c_str(), nullptr, nullptr, nullptr), &std::free);
  if (!decoded) return std::nullopt;
  return std::string(decoded.get());
}

std::optional<std::string> demangle_cxx_symbol(std::string_view symbol, CxxSymbolFormat format) {
  const bool macho = format == CxxSymbolFormat::macho;
  if (!symbol.starts_with(macho ? "__Z" : "_Z")) return std::nullopt;
  return demangle_itanium(macho ? symbol.substr(1) : symbol);
}

std::optional<std::string> demangle_cxx_type(std::string_view encoded_type) {
  return demangle_itanium(encoded_type);
}

std::string linker_symbol_text(std::string_view symbol, CxxSymbolFormat format) {
  auto linkage_name = display_diagnostic_text(symbol);
  if (format == CxxSymbolFormat::elf) linkage_name = std::format("'{}'", linkage_name);
  if (const auto decoded = demangle_cxx_symbol(symbol, format))
    return std::format("'{}' (linker name {})", display_diagnostic_text(*decoded), linkage_name);
  return linkage_name;
}

}  // namespace ycxx::diagnostics
