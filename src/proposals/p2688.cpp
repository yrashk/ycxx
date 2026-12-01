// The P2688R6 lowering: `match` selection statements and expressions, single-pattern tests
// and pattern conditions become C++26 that uses the support header
// `resources/common/include/ycxx/proposals/p2688.hpp`. docs/design/p2688-match.md describes the
// generated code. The rewriter works on the tokens of one file before preprocessing, so it sees
// what the programmer wrote; a construct spelled by a macro expansion is not rewritten.
module ycxx.proposals;

import std;
import ycxx.lex;

namespace ycxx::proposals {
namespace {

using lex::Tk;
using u32 = std::uint32_t;
constexpr u32 none = ~u32{0};

struct Token {
  Tk k = Tk::eof;
  std::uint8_t flags = 0;
  u32 b = 0;  // physical byte offsets into the text
  u32 e = 0;
  std::string_view s;
};

// The tokens of a text, without its preprocessing directives, with the partners of brackets.
struct Tokens {
  std::string_view text;
  std::vector<Token> t;
  std::vector<u32> partner;  // an opening bracket's closer and a closer's opener, or `none`

  explicit Tokens(std::string_view in) : text(in) {
    std::vector<lex::LexDiagnostic> diags;
    lex::Source src(in, diags);
    lex::Tables tables;
    lex::Lexer lx(src, tables, diags);
    const u32 size = static_cast<u32>(in.size());
    for (;;) {
      lex::PpToken p = lx.next();
      if (p.tok.kind == Tk::eof) break;
      if (p.tok.has(lex::tok_flag::line_start) && p.tok.kind == Tk::hash) {
        lx.skip_line();
        continue;
      }
      const u32 b = std::min(src.physical(p.begin), size);
      const u32 e = std::min(std::max(src.physical(p.end), b), size);
      t.push_back(Token{p.tok.kind, p.tok.flags, b, e, in.substr(b, e - b)});
    }
    t.push_back(Token{Tk::eof, 0, size, size, {}});
    partner.assign(t.size(), none);
    std::vector<u32> open;
    for (u32 i = 0; i < t.size(); ++i) {
      const Tk k = t[i].k;
      if (k == Tk::l_paren || k == Tk::l_square || k == Tk::l_brace) open.push_back(i);
      else if (k == Tk::r_paren || k == Tk::r_square || k == Tk::r_brace) {
        const Tk want = k == Tk::r_paren ? Tk::l_paren : k == Tk::r_square ? Tk::l_square : Tk::l_brace;
        // An unbalanced closer is left alone; an unclosed opener is dropped.
        while (!open.empty() && t[open.back()].k != want) open.pop_back();
        if (open.empty()) continue;
        partner[open.back()] = i;
        partner[i] = open.back();
        open.pop_back();
      }
    }
  }

  const Token& operator[](u32 i) const { return t[std::min<std::size_t>(i, t.size() - 1)]; }
  u32 size() const { return static_cast<u32>(t.size() - 1); }  // without the eof
  bool is(u32 i, Tk k) const { return (*this)[i].k == k; }
  bool id(u32 i, std::string_view s) const { return (*this)[i].k == Tk::identifier && (*this)[i].s == s; }
  bool ident(u32 i) const { return (*this)[i].k == Tk::identifier; }
  // `=>`: `=` immediately followed by `>`.
  bool arrow(u32 i) const { return is(i, Tk::equal) && is(i + 1, Tk::greater) && (*this)[i].e == (*this)[i + 1].b; }
  // The index after a bracketed group that starts at `i`, or i + 1.
  u32 skip(u32 i) const {
    const Tk k = (*this)[i].k;
    if ((k == Tk::l_paren || k == Tk::l_square || k == Tk::l_brace) && partner[i] != none) return partner[i] + 1;
    return i + 1;
  }
  // The text of tokens [b, e), as written (comments and line breaks included).
  std::string_view span(u32 b, u32 e) const {
    if (b >= e) return {};
    return text.substr((*this)[b].b, (*this)[e - 1].e - (*this)[b].b);
  }
  // The text of tokens [b, e) on one line, without comments.
  std::string flat(u32 b, u32 e) const {
    std::string out;
    for (u32 i = b; i < e; ++i) {
      if (i > b && ((*this)[i].flags & lex::tok_flag::whitespace)) out += ' ';
      out += (*this)[i].s;
    }
    return out;
  }
  u32 line_of_offset(u32 off) const { return static_cast<u32>(std::ranges::count(text.substr(0, off), '\n')) + 1; }
};

bool one_of(std::string_view s, std::initializer_list<std::string_view> words) {
  return std::ranges::find(words, s) != words.end();
}

bool type_keyword(std::string_view s) {
  return one_of(s, {"int", "char", "char8_t", "char16_t", "char32_t", "wchar_t", "bool", "short", "long", "float", "double",
                    "void", "signed", "unsigned", "auto", "__int128"});
}
bool cv_keyword(std::string_view s) { return s == "const" || s == "volatile"; }
bool decl_keyword(std::string_view s) {
  return type_keyword(s) || cv_keyword(s) || one_of(s, {"typename", "struct", "class", "enum", "union", "decltype"});
}
bool not_a_name(std::string_view s) {
  return decl_keyword(s) || one_of(s, {"if", "case", "return", "constexpr", "consteval", "static", "thread_local", "mutable",
                                       "noexcept", "requires", "operator", "this", "true", "false", "nullptr", "sizeof"});
}

// Collapses a text onto one line without comments, keeping its tokens.
std::string collapse(std::string_view text) {
  Tokens toks(text);
  bool directive = false;
  // A text with a preprocessing directive (a `#line` from a nested lowering) is kept as it is.
  for (std::size_t at = 0; at < text.size();) {
    std::size_t nl = text.find('\n', at);
    std::string_view line = text.substr(at, nl == std::string_view::npos ? std::string_view::npos : nl - at);
    const std::size_t first = line.find_first_not_of(" \t");
    if (first != std::string_view::npos && line[first] == '#') directive = true;
    if (nl == std::string_view::npos) break;
    at = nl + 1;
  }
  if (directive) return std::string(text);
  return toks.flat(0, toks.size());
}

// ---------------------------------------------------------------------------------------------
// Patterns ([P2688R6] §5.1, §6).

struct Pattern;

struct Element {
  enum class kind : std::uint8_t { pattern, rest, rest_decl, expr_pack, type_pack } k = kind::pattern;
  u32 pattern = none;   // index into the decomposition's kids
  std::string spec;     // rest_decl: its declaration without the pack name (`auto&&`)
  std::string name;     // rest_decl: the pack's name, or empty
  std::string text;     // expr_pack and type_pack: the pattern of the expansion (`Values`)
};

enum class selector : std::uint8_t { projection, type, constraint, name, name_only, empty };

struct Pattern {
  enum class kind : std::uint8_t { wildcard, value, name, decl, placeholder, binding, paren, either, decomp, alt } k =
      kind::wildcard;
  u32 b = 0;  // its tokens
  u32 e = 0;
  std::string text;      // value and name: the expression; decl: the declared type without the name
  std::string decl;      // decl, placeholder, binding: the declaration as written
  std::string unnamed;   // placeholder: the declaration without its name
  std::string form;      // placeholder: its `pform`, or empty for a form the library does not deduce
  std::string constraint;       // placeholder: its type-constraint's concept, or empty
  std::string constraint_args;  // and its template arguments after the deduced type, with `, `
  bool named = false;    // decl, placeholder: introduces a name
  std::size_t arity = 0; // binding: the number of names; with a pack, the names other than it
  bool pack = false;     // binding: has a structured-binding pack
  std::vector<Pattern> kids;
  std::vector<Element> elems;  // decomp
  selector sel = selector::projection;
  std::string sel_text;  // alt: the type, the concept-id's name, or the selector name (`value`, `index<I>`)
  std::string sel_args;  // alt with a constraint: its template arguments after the subject, with a leading `, `
};

struct Parsed {
  bool ok = true;
  u32 at = 0;
  std::string message;
};

// ---------------------------------------------------------------------------------------------
// What the scope around a token is, found lexically: whether it is in a templated entity, and
// whether it is in block scope.

struct ScopeInfo {
  std::vector<std::uint8_t> templated;
  std::vector<std::uint8_t> block;
  std::vector<std::uint8_t> control_close;  // a `)` that ends an if/for/while/switch head
  std::vector<char> frame;                  // n namespace, c class, f function, b block, i expression braces
  std::set<std::string, std::less<>> types;
  std::set<std::string, std::less<>> type_packs;
  std::set<std::string, std::less<>> concepts;
  bool match_is_type = false;
};

ScopeInfo scan_scopes(const Tokens& T) {
  ScopeInfo info;
  const u32 n = T.size();
  info.templated.assign(n + 1, 0);
  info.block.assign(n + 1, 0);
  info.control_close.assign(n + 1, 0);
  info.frame.assign(n + 1, 'n');
  struct Frame {
    char kind;  // n namespace, c class, f function body, b block, i braces of an expression
    bool templated;
    bool block;
  };
  struct Paren {
    u32 open;
    bool control;
    bool has_auto;
    bool lambda_template;
  };
  std::vector<Frame> frames{{'n', false, false}};
  std::vector<Paren> parens;
  std::optional<Paren> last_paren;
  u32 last_close = none;
  u32 since = 0;  // the token after the last `;`, `{` or `}`
  bool pending_template = false;
  bool lambda_template = false;
  for (u32 i = 0; i < n; ++i) {
    const Token& tk = T[i];
    if (T.id(i, "template") && T.is(i + 1, Tk::less)) {
      // A template head. Record its parameters, and skip it.
      pending_template = true;
      int depth = 0;
      u32 j = i + 1;
      for (; j < n; ++j) {
        if (T.is(j, Tk::less)) ++depth;
        else if (T.is(j, Tk::greater)) --depth;
        else if (T.is(j, Tk::greatergreater)) depth -= 2;
        else if (T.is(j, Tk::l_paren) || T.is(j, Tk::l_square)) j = T.skip(j) - 1;
        else if ((T.id(j, "typename") || T.id(j, "class")) && T.is(j + 1, Tk::ellipsis) && T.ident(j + 2)) {
          info.type_packs.emplace(T[j + 2].s);
          info.types.emplace(T[j + 2].s);
        } else if ((T.id(j, "typename") || T.id(j, "class")) && T.ident(j + 1))
          info.types.emplace(T[j + 1].s);
        if (depth <= 0) break;
      }
      for (u32 k = i; k <= j && k < n; ++k) {
        info.templated[k] = frames.back().templated;
        info.block[k] = frames.back().block;
        info.frame[k] = frames.back().kind;
      }
      i = j;
      continue;
    }
    if (T.id(i, "concept") && T.ident(i + 1)) info.concepts.emplace(T[i + 1].s);
    if ((T.id(i, "struct") || T.id(i, "class") || T.id(i, "union") || T.id(i, "enum")) && T.ident(i + 1)) {
      u32 j = i + 1;
      if (T.id(j, "class") || T.id(j, "struct")) ++j;
      if (T.ident(j)) {
        info.types.emplace(T[j].s);
        if (T[j].s == "match") info.match_is_type = true;
      }
    }
    if (T.id(i, "using") && T.ident(i + 1) && T.is(i + 2, Tk::equal)) {
      info.types.emplace(T[i + 1].s);
      if (T[i + 1].s == "match") info.match_is_type = true;
    }
    if (T.id(i, "typedef")) {
      u32 j = i;
      while (j < n && !T.is(j, Tk::semi)) j = T.skip(j);
      if (j > i && T.ident(j - 1)) info.types.emplace(T[j - 1].s);
    }
    if (tk.k == Tk::r_square && T.is(i + 1, Tk::less)) lambda_template = true;
    if (tk.k == Tk::l_paren) {
      const bool control = T.id(i - 1, "if") || T.id(i - 1, "for") || T.id(i - 1, "while") || T.id(i - 1, "switch") ||
                           T.id(i - 1, "catch") || (T.id(i - 1, "constexpr") && T.id(i - 2, "if"));
      parens.push_back(Paren{i, control, false, lambda_template});
      lambda_template = false;
    } else if (tk.k == Tk::r_paren) {
      if (!parens.empty()) {
        last_paren = parens.back();
        if (parens.back().control) info.control_close[i] = 1;
        parens.pop_back();
        last_close = i;
      }
    } else if (T.id(i, "auto") && !parens.empty()) {
      parens.back().has_auto = true;
    }
    if (tk.k == Tk::l_brace) {
      Frame f{'i', frames.back().templated, frames.back().block};
      // A body follows a declarator's or a control statement's closing parenthesis and only
      // specifiers: `) const noexcept -> T {`.
      bool body = false;
      if (last_paren && last_close != none && last_close + 1 >= since) {
        body = true;
        bool trailing = false;
        for (u32 j = last_close + 1; j < i && body; ++j) {
          if (trailing) {
            if (T.is(j, Tk::equal) || T.is(j, Tk::semi)) body = false;
            continue;
          }
          if (T.is(j, Tk::arrow) || T.id(j, "requires")) trailing = true;
          else if (T.id(j, "noexcept") || T.id(j, "throw")) {
            if (T.is(j + 1, Tk::l_paren)) j = T.skip(j + 1) - 1;
          } else if (T.is(j, Tk::l_square) && T.is(j + 1, Tk::l_square)) j = T.skip(j) - 1;
          else if (!(T.id(j, "const") || T.id(j, "volatile") || T.id(j, "override") || T.id(j, "final") ||
                     T.id(j, "mutable") || T.id(j, "constexpr") || T.id(j, "consteval") || T.id(j, "static") ||
                     T.id(j, "try") || T.is(j, Tk::amp) || T.is(j, Tk::ampamp)))
            body = false;
        }
      }
      bool class_head = false;
      if (!body) {
        for (u32 j = since; j < i; ++j) {
          if (T.is(j, Tk::equal) || T.is(j, Tk::l_paren) || T.id(j, "return")) {
            class_head = false;
            break;
          }
          if (T.id(j, "struct") || T.id(j, "class") || T.id(j, "union") || T.id(j, "enum")) class_head = true;
          if (T.id(j, "namespace")) {
            f = Frame{'n', false, false};
            class_head = false;
            body = false;
            break;
          }
        }
      }
      const Token& p = T[i - 1];
      if (body) {
        if (last_paren->control) f = Frame{'b', frames.back().templated, true};
        else {
          f = Frame{'f', frames.back().templated || pending_template || last_paren->has_auto || last_paren->lambda_template,
                    true};
          pending_template = false;
        }
      } else if (class_head) {
        f = Frame{'c', frames.back().templated || pending_template, false};
        pending_template = false;
      } else if (f.kind != 'n' && i > 0 &&
                 (p.k == Tk::semi || p.k == Tk::l_brace || p.k == Tk::r_brace || p.k == Tk::colon || T.id(i - 1, "else") ||
                  T.id(i - 1, "do") || T.id(i - 1, "try") || (p.k == Tk::r_paren && info.control_close[i - 1])) &&
                 (frames.back().kind == 'f' || frames.back().kind == 'b')) {
        f = Frame{'b', frames.back().templated, true};
      }
      frames.push_back(f);
      since = i + 1;
      last_paren.reset();
    } else if (tk.k == Tk::r_brace) {
      if (frames.size() > 1) frames.pop_back();
      since = i + 1;
      last_paren.reset();
    } else if (tk.k == Tk::semi && parens.empty()) {
      since = i + 1;
      pending_template = false;
      last_paren.reset();
    }
    info.templated[i] = frames.back().templated;
    info.block[i] = frames.back().block;
    info.frame[i] = frames.back().kind;
  }
  return info;
}

// ---------------------------------------------------------------------------------------------
// The rewriter.

constexpr std::string_view lib = "::ycxx::p2688::";

class Rewriter {
public:
  Rewriter(std::string_view text, const Options& options) : T(text), options_(options) { scope_ = scan_scopes(T); }

  Result run() {
    std::string out = rewrite_range(0, T.size(), true, 0, static_cast<u32>(T.text.size()));
    Result r;
    r.changed = changed_;
    r.diagnostics = std::move(diags_);
    if (!changed_) {
      r.text = std::string(T.text);
      return r;
    }
    if (options_.include_support && used_support_) {
      const std::string include =
          std::format("#include <{}>{}", p2688_support_header, options_.keep_original ? "  // <p2688r6/>" : "");
      const auto [at, own_line] = include_site();
      if (options_.keep_lines && options_.how == mode::source)
        // Another compiler reads the rewritten file under its own name: `#line` names the
        // original, which needs a line of its own anyway.
        out = include + "\n" + line_directive(1) + out;
      else if (own_line) out.insert(at, include + "\n");
      else if (at != none) out.insert(at, include + " ");
      else out = include + "\n" + line_directive(1) + out;
    }
    r.text = std::move(out);
    return r;
  }

private:
  Tokens T;
  Options options_;
  ScopeInfo scope_;
  std::vector<Diagnostic> diags_;
  bool changed_ = false;
  bool used_support_ = false;
  int nesting_ = 0;  // constructs being lowered around the current position
  u32 first_use_ = none;  // the offset of the first lowered construct
  int counter_ = 0;

  // The state of the lowering of one match selection, pattern condition or test.
  struct Ctx {
    bool templated = false;       // lexically in a templated entity: inapplicable cases are omitted
    bool block = false;           // in block scope: a lambda may capture by reference
    int expansions = 0;           // enclosing expansion statements of the lowering
    bool constant = false;        // `match constexpr`
    bool guarded = false;         // the case being lowered has a guard
    std::string ctl;              // the variable that carries break/continue out of expansions
    bool* ctl_used = nullptr;
  };

  using Cont = std::function<std::string(const std::vector<std::string>& binds, bool dup, const Ctx& ctx)>;

  struct Subject {
    std::string var;   // the variable that holds it
    std::string type;  // its type, as a reference type that carries its value category
    std::string fwd;   // it, forwarded
  };

  std::string fresh(std::string_view what) { return std::format("ycxx_{}{}", what, ++counter_); }

  static Subject subject_of(const std::string& var) {
    return Subject{var, std::format("decltype({})", var), std::format("static_cast<decltype({0})&&>({0})", var)};
  }

  void error(u32 tok, std::string message) {
    const u32 off = T[tok].b;
    const u32 line = T.line_of_offset(off);
    const std::size_t line_start = T.text.rfind('\n', off == 0 ? 0 : off - 1);
    const u32 col = static_cast<u32>(off - (line_start == std::string_view::npos || off == 0 ? 0 : line_start + 1)) + 1;
    diags_.push_back(Diagnostic{off, line, col, std::move(message)});
  }

  // -------------------------------------------------------------------------------------------
  // Walking the text.

  // The rewritten text of tokens [a, b), from byte `from` to byte `to`. `stmt_start` says that
  // token a begins a statement.
  std::string rewrite_range(u32 a, u32 b, bool stmt_start, u32 from, u32 to) {
    std::string out;
    u32 cursor = from;
    for (u32 i = a; i < b;) {
      out += T.text.substr(cursor, T[i].b - cursor);
      cursor = T[i].b;
      std::optional<std::pair<u32, std::string>> done;
      if (T.id(i, "std") && T.is(i + 1, Tk::coloncolon) &&
          (T.id(i + 2, "alternative_traits") || T.id(i + 2, "alternative_info"))) {
        used_support_ = true;
        changed_ = true;
        first_use_ = std::min(first_use_, T[i].b);
        // `std::` becomes `ycxx::p2688::` (without `::`, which a class-head cannot start with);
        // the name itself is copied below.
        out += "ycxx::p2688::";
        cursor = T[i + 2].b;
        i += 2;
        continue;
      }
      ++nesting_;
      if (T.id(i, "match") && !(i > a && (T.is(i - 1, Tk::period) || T.is(i - 1, Tk::arrow) || T.is(i - 1, Tk::coloncolon))))
        done = try_match(i, b, i == a ? stmt_start : statement_context(i));
      else if ((T.id(i, "if") || T.id(i, "while") || T.id(i, "for")) && !(i > a && T.id(i - 1, "template")))
        done = try_condition(i, b);
      else if (T.id(i, "return") && T.id(i + 1, "match"))
        done = try_return_match(i, b);
      --nesting_;
      if (done) {
        const std::string lowered = layout(done->second, T[i].b);
        if (nesting_ == 0 && options_.keep_original) {
          std::string original(T.span(i, done->first));
          for (std::size_t at = 0; (at = original.find("*/", at)) != std::string::npos; at += 3) original.replace(at, 2, "*\\/");
          out += std::format("/*<p2688r6>{}</p2688r6>*/\n{}{}\n{}/*</p2688r6>*/", original, indent_at(T[i].b), lowered,
                             indent_at(T[i].b));
        } else out += lowered;
        changed_ = true;
        used_support_ = true;
        first_use_ = std::min(first_use_, T[i].b);
        const u32 end = done->first;
        cursor = end > i ? T[end - 1].e : T[i].b;
        if (options_.keep_lines) out += line_fix(T[i].b, cursor, done->second);
        i = end;
        continue;
      }
      out += T[i].s;
      cursor = T[i].e;
      ++i;
    }
    if (cursor < to) out += T.text.substr(cursor, to - cursor);
    return out;
  }

  // The whitespace that starts the line holding byte `at`.
  std::string indent_at(u32 at) const {
    const std::size_t line = T.text.rfind('\n', at == 0 ? 0 : at - 1);
    const std::size_t from = line == std::string_view::npos || at == 0 ? 0 : line + 1;
    std::size_t to = from;
    while (to < T.text.size() && (T.text[to] == ' ' || T.text[to] == '\t')) ++to;
    return std::string(T.text.substr(from, to - from));
  }

  // The generated code marks where a line may break with U+001F. Keeping lines, a mark is a
  // space; otherwise it is a line break, indented by the depth of braces from the indentation
  // of the line where the construct began.
  std::string layout(const std::string& text, u32 at) const {
    std::string out;
    if (options_.keep_lines) {
      for (char c : text) out += c == '\x1f' ? ' ' : c;
      return out;
    }
    const std::string base = indent_at(at);
    int depth = 0;
    char quote = 0;
    bool line_comment = false, block_comment = false;
    for (std::size_t i = 0; i < text.size(); ++i) {
      const char c = text[i];
      if (line_comment) {
        line_comment = c != '\n';
      } else if (block_comment) {
        if (c == '*' && i + 1 < text.size() && text[i + 1] == '/') block_comment = false, out += c, c == 0 ? 0 : ++i, out += '/';
        if (!block_comment) continue;
      } else if (quote) {
        if (c == '\\' && i + 1 < text.size()) {
          out += c;
          out += text[++i];
          continue;
        }
        if (c == quote) quote = 0;
      } else if (c == '"' || (c == '\'' && !(i > 0 && std::isalnum(static_cast<unsigned char>(text[i - 1]))))) quote = c;
      else if (c == '/' && i + 1 < text.size() && text[i + 1] == '/') line_comment = true;
      else if (c == '/' && i + 1 < text.size() && text[i + 1] == '*') block_comment = true;
      else if (c == '{') ++depth;
      else if (c == '}') --depth;
      else if (c == '\x1f') {
        while (!out.empty() && out.back() == ' ') out.pop_back();
        std::size_t j = i + 1;
        while (j < text.size() && (text[j] == ' ' || text[j] == '\x1f')) ++j;
        if (j >= text.size()) break;
        const int d = text[j] == '}' ? depth - 1 : depth;
        out += '\n' + base + std::string(static_cast<std::size_t>(std::max(d, 0)) * 2, ' ');
        i = j - 1;
        continue;
      }
      out += c;
    }
    return out;
  }

  std::string line_directive(u32 line) const {
    if (options_.path.empty()) return std::format("#line {}\n", line);
    std::string quoted;
    for (char c : options_.path) {
      if (c == '\\' || c == '"') quoted += '\\';
      quoted += c;
    }
    return std::format("#line {} \"{}\"\n", line, quoted);
  }

  // Where the support header's `#include` goes, in the text before the first token (which the
  // rewritten text keeps as it was). When lines are kept, the directive takes over a blank or
  // `//`-only line ahead of all code, outside conditional inclusion (an include guard aside),
  // so that no line moves: {offset, false}; with no such line, {none, false}. Otherwise it goes
  // on a line of its own after the last `#include` ahead of all code: {offset, true}.
  std::pair<u32, bool> include_site() const {
    const std::string_view text = T.text;
    const u32 code = T.size() > 0 ? T[0].b : static_cast<u32>(text.size());
    const u32 limit = std::min<u32>(first_use_, static_cast<u32>(text.size()));
    // The token at or after an offset, for the scope of a line after the first code.
    u32 next_token = 0;
    int depth = 0;
    bool in_comment = false;
    bool guard = false;   // the first conditional is an include guard
    int directives = 0;
    std::string guard_name;
    u32 after_include = 0;
    u32 host = none;
    for (u32 at = 0; at < limit;) {
      std::size_t nl = text.find('\n', at);
      if (nl == std::string_view::npos || nl >= limit) break;
      while (next_token < T.size() && T[next_token].b < at) ++next_token;
      // After the first code, a line hosts the include only at namespace scope, between two
      // declarations: after a `;` or `}` and before a token that starts a declaration.
      const bool between = at < code ||
                           (next_token > 0 && next_token < T.size() && T[next_token].b >= nl &&
                            scope_.frame[next_token] == 'n' && scope_.frame[next_token - 1] == 'n' &&
                            (T.is(next_token - 1, Tk::semi) || T.is(next_token - 1, Tk::r_brace)) &&
                            !T.is(next_token, Tk::semi) && T[next_token - 1].e <= at);
      std::string_view line = text.substr(at, nl - at);
      const bool continued = !line.empty() && line.back() == '\\';
      std::string_view trimmed = line.substr(std::min(line.size(), line.find_first_not_of(" \t")));
      const bool starts_in_comment = in_comment;
      for (std::size_t i = 0; i + 1 < line.size(); ++i) {
        if (!in_comment && line[i] == '/' && line[i + 1] == '/') break;
        if (!in_comment && line[i] == '/' && line[i + 1] == '*') in_comment = true, ++i;
        else if (in_comment && line[i] == '*' && line[i + 1] == '/') in_comment = false, ++i;
      }
      if (!starts_in_comment && trimmed.starts_with('#')) {
        std::string_view d = trimmed.substr(1);
        d = d.substr(std::min(d.size(), d.find_first_not_of(" \t")));
        auto word = [&](std::string_view w) { return d.starts_with(w) && (d.size() == w.size() || !std::isalnum(static_cast<unsigned char>(d[w.size()]))); };
        ++directives;
        if (word("if") || word("ifdef") || word("ifndef")) {
          if (directives == 1 && word("ifndef")) {
            guard = true;
            guard_name = std::string(d.substr(6, d.find_first_of(" \t/", 7) == std::string_view::npos ? std::string_view::npos : d.find_first_of(" \t/", 7) - 6));
            guard_name.erase(0, guard_name.find_first_not_of(" \t"));
          }
          ++depth;
        } else if (word("endif")) --depth;
        else if (word("define") && directives == 2 && guard) {
          // keeps `guard`
        } else if (directives == 2) guard = false;
        if (word("include") && at < code && (depth == 0 || (depth == 1 && guard))) after_include = static_cast<u32>(nl + 1);
      } else if (between && !starts_in_comment && !in_comment && !continued && host == none &&
                 (depth == 0 || (depth == 1 && guard)) && (trimmed.empty() || trimmed.starts_with("//")) &&
                 !(at > 0 && text[at - 1] == '\n' && at >= 2 && text[at - 2] == '\\')) {
        host = at;
      }
      at = static_cast<u32>(nl + 1);
    }
    if (!options_.keep_lines) return {after_include, true};
    return {host, false};
  }

  // In compile mode the lowering of the text [from, to) keeps the lines that follow it in place.
  std::string line_fix(u32 from, u32 to, const std::string& lowered) const {
    const auto original = static_cast<std::size_t>(std::ranges::count(T.text.substr(from, to - from), '\n'));
    const auto produced = static_cast<std::size_t>(std::ranges::count(lowered, '\n'));
    if (produced == original) return {};
    if (produced < original) return std::string(original - produced, '\n');
    return "\n" + line_directive(T.line_of_offset(to));
  }

  // Whether the token at `i` begins a statement.
  bool statement_context(u32 i) const {
    if (i == 0) return true;
    const Token& p = T[i - 1];
    if (p.k == Tk::semi || p.k == Tk::l_brace || p.k == Tk::r_brace) return true;
    if (T.id(i - 1, "else") || T.id(i - 1, "do")) return true;
    if (p.k == Tk::r_paren && scope_.control_close[i - 1]) return true;
    if (p.k == Tk::r_square && T.is(i - 2, Tk::r_square)) return true;  // after an attribute
    if (p.k == Tk::colon && i >= 2 && T.ident(i - 2) &&
        (T.is(i - 3, Tk::semi) || T.is(i - 3, Tk::l_brace) || T.is(i - 3, Tk::r_brace) || T.id(i - 2, "default") ||
         T.id(i - 2, "public") || T.id(i - 2, "private") || T.id(i - 2, "protected")))
      return true;
    if (T.arrow(i - 2)) return true;  // a handler of an enclosing match selection statement
    return false;
  }

  // The index after the statement that starts at `i`.
  u32 statement_end(u32 i, u32 limit) const {
    if (i >= limit) return limit;
    if (T.is(i, Tk::l_brace)) return std::min(T.skip(i), limit);
    if (T.is(i, Tk::l_square) && T.is(i + 1, Tk::l_square)) return statement_end(T.skip(i), limit);
    if (T.id(i, "if")) {
      u32 j = i + 1;
      if (T.id(j, "constexpr")) ++j;
      if (T.is(j, Tk::exclaim)) ++j;
      if (T.id(j, "consteval")) {
        j = statement_end(j + 1, limit);
      } else {
        j = statement_end(T.skip(j), limit);
      }
      if (T.id(j, "else")) j = statement_end(j + 1, limit);
      return j;
    }
    if (T.id(i, "template") && T.id(i + 1, "for")) return statement_end(i + 1, limit);
    if (T.id(i, "for") || T.id(i, "while") || T.id(i, "switch")) return statement_end(T.skip(i + 1), limit);
    if (T.id(i, "do")) {
      u32 j = statement_end(i + 1, limit);
      if (T.id(j, "while")) j = T.skip(j + 1);
      if (T.is(j, Tk::semi)) ++j;
      return j;
    }
    if (T.id(i, "try")) {
      u32 j = T.skip(i + 1);
      while (T.id(j, "catch")) j = T.skip(T.skip(j + 1));
      return j;
    }
    if (T.id(i, "match")) {
      u32 j = i + 1;
      if (T.id(j, "constexpr")) ++j;
      if (T.is(j, Tk::l_paren)) {
        j = T.skip(j);
        if (T.is(j, Tk::l_brace)) return T.skip(j);
      }
    }
    if (T.ident(i) && T.is(i + 1, Tk::colon) && !one_of(T[i].s, {"case", "default"})) return statement_end(i + 2, limit);
    u32 j = i;
    while (j < limit && !T.is(j, Tk::semi)) {
      if (T.is(j, Tk::r_brace) || T.is(j, Tk::r_paren) || T.is(j, Tk::r_square)) return j;
      j = T.skip(j);
    }
    return j < limit ? j + 1 : limit;
  }

  // -------------------------------------------------------------------------------------------
  // Parsing patterns.

  bool pattern_end(u32 i) const {
    const Token& tk = T[i];
    return tk.k == Tk::eof || T.arrow(i) || tk.k == Tk::pipepipe || tk.k == Tk::comma || tk.k == Tk::r_square ||
           tk.k == Tk::r_brace || tk.k == Tk::r_paren || tk.k == Tk::semi || tk.k == Tk::equal || tk.k == Tk::ellipsis ||
           tk.k == Tk::ampamp || T.id(i, "if");
  }

  // The end of an inclusive-or-expression that starts at `i`.
  u32 expression_end(u32 i) const {
    u32 j = i;
    while (true) {
      const Token& tk = T[j];
      if (tk.k == Tk::eof || T.arrow(j) || tk.k == Tk::pipepipe || tk.k == Tk::ampamp || tk.k == Tk::comma ||
          tk.k == Tk::r_square || tk.k == Tk::r_brace || tk.k == Tk::r_paren || tk.k == Tk::semi || tk.k == Tk::equal ||
          tk.k == Tk::question || tk.k == Tk::colon || tk.k == Tk::ellipsis || T.id(j, "if"))
        return j;
      j = T.skip(j);
    }
  }

  // The index after balanced template arguments at `i` (a `<`), or `none`.
  u32 template_args_end(u32 i) const {
    int depth = 0;
    for (u32 j = i; j < T.size(); ++j) {
      const Tk k = T[j].k;
      if (k == Tk::less) ++depth;
      else if (k == Tk::greater) --depth;
      else if (k == Tk::greatergreater) depth -= 2;
      else if (k == Tk::l_paren || k == Tk::l_square || k == Tk::l_brace) {
        j = T.skip(j) - 1;
        continue;
      } else if (k == Tk::semi || k == Tk::r_brace || k == Tk::r_paren || k == Tk::r_square || T.arrow(j) || k == Tk::eof)
        return none;
      if (depth <= 0) return depth == 0 || k == Tk::greatergreater ? j + 1 : none;
    }
    return none;
  }

  // The end of a (possibly qualified) name with template arguments at `i`, or `i`.
  u32 name_end(u32 i) const {
    u32 j = i;
    if (T.is(j, Tk::coloncolon)) ++j;
    while (true) {
      if (T.id(j, "template")) ++j;
      if (!T.ident(j) || not_a_name(T[j].s)) return j == i ? i : j;
      ++j;
      if (T.is(j, Tk::less)) {
        const u32 e = template_args_end(j);
        if (e != none && (pattern_end(e) || T.ident(e) || T.is(e, Tk::coloncolon) || T.is(e, Tk::amp) ||
                          T.is(e, Tk::ampamp) || T.is(e, Tk::star) || T.is(e, Tk::l_paren) || T.is(e, Tk::colon)))
          j = e;
      }
      if (T.is(j, Tk::coloncolon) && !T.is(j + 1, Tk::star)) {
        ++j;
        continue;
      }
      return j;
    }
  }

  // Whether `(` at `i` starts a parenthesized declarator that an array or function suffix makes
  // necessary: `(*f)()`, `(&a)[5]`, `(C::*m)`.
  bool paren_declarator(u32 i) const {
    if (!T.is(i, Tk::l_paren)) return false;
    u32 j = i + 1;
    if (!(T.is(j, Tk::star) || T.is(j, Tk::amp) || T.is(j, Tk::ampamp) || T.is(j, Tk::coloncolon) || T.ident(j)))
      return false;
    const u32 close = T.partner[i];
    if (close == none) return false;
    // A member pointer `(C::*m)` also needs a `::*` inside.
    bool ptr = false;
    for (u32 k = j; k < close; ++k)
      if (T.is(k, Tk::star) || T.is(k, Tk::amp) || T.is(k, Tk::ampamp)) ptr = true;
    return ptr && (T.is(close + 1, Tk::l_paren) || T.is(close + 1, Tk::l_square));
  }

  // Classifies the primary pattern at `i` as a declaration (true) or an expression.
  bool declaration_at(u32 i) const {
    if (T.ident(i) && decl_keyword(T[i].s)) {
      // `int(x)`, `bool(x)`, `auto(x)` and `auto{x}` are expressions ([P2688R6] §13.5).
      if (type_keyword(T[i].s) && T.is(i + 1, Tk::l_brace)) return false;
      if (type_keyword(T[i].s) && T.is(i + 1, Tk::l_paren)) return paren_declarator(i + 1);
      return true;
    }
    if (!(T.ident(i) || T.is(i, Tk::coloncolon))) return false;
    const u32 j = name_end(i);
    if (j == i) return false;
    if (pattern_end(j)) return false;  // a bare name: lowered by name<...>(0)
    if (T.ident(j)) return !T.id(j, "if");
    if (T.is(j, Tk::coloncolon) && T.is(j + 1, Tk::star)) return true;
    if (T.is(j, Tk::l_paren)) return paren_declarator(j);
    if (T.is(j, Tk::amp) || T.is(j, Tk::ampamp) || T.is(j, Tk::star)) {
      u32 k = j;
      while (T.is(k, Tk::amp) || T.is(k, Tk::ampamp) || T.is(k, Tk::star) || T.id(k, "const") || T.id(k, "volatile")) ++k;
      if (pattern_end(k)) return true;
      if (T.ident(k) && pattern_end(k + 1)) {
        // `T * x`: a declaration unless `T` is known to be a variable ([P2688R6] §5.6).
        return true;
      }
      if (T.is(k, Tk::l_paren)) return paren_declarator(k);
      return false;
    }
    return false;
  }

  Parsed parse_pattern(u32& i, Pattern& out) {
    Pattern first;
    const u32 b = i;
    if (Parsed r = parse_primary(i, first); !r.ok) return r;
    if (!T.is(i, Tk::pipepipe)) {
      out = std::move(first);
      return {};
    }
    out = Pattern{};
    out.k = Pattern::kind::either;
    out.b = b;
    out.kids.push_back(std::move(first));
    while (T.is(i, Tk::pipepipe)) {
      ++i;
      Pattern next;
      if (Parsed r = parse_primary(i, next); !r.ok) return r;
      out.kids.push_back(std::move(next));
    }
    out.e = i;
    return {};
  }

  Parsed fail(u32 at, std::string message) { return Parsed{false, at, std::move(message)}; }

  Parsed parse_primary(u32& i, Pattern& p) {
    p = Pattern{};
    p.b = i;
    if (pattern_end(i)) return fail(i, "expected a pattern");
    if (T.id(i, "_") && pattern_end(i + 1)) {
      p.k = Pattern::kind::wildcard;
      p.e = ++i;
      return {};
    }
    if (T.is(i, Tk::l_paren)) {
      const u32 close = T.partner[i];
      if (close != none && pattern_end(close + 1)) {
        u32 j = i + 1;
        Pattern inner;
        if (Parsed r = parse_pattern(j, inner); !r.ok) return r;
        if (j != close) return fail(j, "expected ')' after the pattern");
        p.k = Pattern::kind::paren;
        p.kids.push_back(std::move(inner));
        i = close + 1;
        p.e = i;
        return {};
      }
    }
    if (T.is(i, Tk::l_square) && !T.is(i + 1, Tk::l_square)) return parse_decomposition(i, p);
    if (T.is(i, Tk::l_brace)) return parse_alternative(i, p);
    if (declaration_at(i)) return parse_declaration(i, p);
    const u32 e = expression_end(i);
    if (e == i) return fail(i, "expected a pattern");
    const u32 ne = name_end(i);
    p.k = ne == e && (T.ident(i) || T.is(i, Tk::coloncolon)) && !T.id(i, "true") && !T.id(i, "false") &&
                  !T.id(i, "nullptr") && !T.id(i, "this")
              ? Pattern::kind::name
              : Pattern::kind::value;
    p.text = std::string(T.span(i, e));
    i = e;
    p.e = e;
    return {};
  }

  Parsed parse_declaration(u32& i, Pattern& p) {
    const u32 b = i;
    u32 e = i;
    // A structured-binding declaration: `auto&& [a, b]`.
    while (!pattern_end(e) || (T.is(e, Tk::ampamp) && e > b)) {
      if (T.is(e, Tk::l_square)) {
        const u32 close = T.partner[e];
        if (close == none) return fail(e, "unbalanced '['");
        p.k = Pattern::kind::binding;
        p.decl = std::string(T.span(b, close + 1));
        for (u32 k = e + 1; k < close; ++k) {
          if (T.is(k, Tk::ellipsis)) p.pack = true;
          else if (T.ident(k)) ++p.arity;
        }
        if (p.pack) --p.arity;
        i = close + 1;
        p.e = i;
        return {};
      }
      if (T.is(e, Tk::l_paren) || T.is(e, Tk::l_brace) || T.is(e, Tk::less)) {
        if (T.is(e, Tk::less)) {
          const u32 end = template_args_end(e);
          if (end == none) break;
          e = end;
          continue;
        }
        e = T.skip(e);
        continue;
      }
      ++e;
    }
    // The declarator-id: the identifier after the type specifiers.
    bool have_type = false;
    u32 name = none;
    for (u32 k = b; k < e; ++k) {
      if (T.is(k, Tk::l_paren) && k > b && T.id(k - 1, "decltype")) {
        k = T.skip(k) - 1;
        have_type = true;
        continue;
      }
      if (T.is(k, Tk::less)) {
        const u32 end = template_args_end(k);
        if (end != none) k = end - 1;
        continue;
      }
      if (!T.ident(k)) continue;
      const std::string_view s = T[k].s;
      if (cv_keyword(s) || one_of(s, {"typename", "struct", "class", "enum", "union", "decltype"})) continue;
      if (type_keyword(s)) {
        have_type = true;
        continue;
      }
      if (T.is(k + 1, Tk::coloncolon) || T.is(k - 1, Tk::coloncolon)) {
        have_type = true;
        continue;
      }
      if (!have_type) {
        have_type = true;
        continue;
      }
      name = k;
    }
    p.decl = std::string(T.span(b, e));
    p.named = name != none;
    std::string without;
    for (u32 k = b; k < e; ++k) {
      if (k == name) continue;
      if (k > b && (T[k].flags & lex::tok_flag::whitespace)) without += ' ';
      without += T[k].s;
    }
    bool placeholder = false;
    for (u32 k = b; k < e; ++k)
      if (T.id(k, "auto")) placeholder = true;
    if (placeholder) {
      p.k = Pattern::kind::placeholder;
      p.unnamed = without;
      placeholder_form(b, e, name, p);
    } else {
      p.k = Pattern::kind::decl;
      p.text = without;
    }
    i = e;
    p.e = e;
    return {};
  }

  // The library's form of a placeholder declaration [b, e) with declarator-id `name`:
  // [cv] [type-constraint] auto [cv] [& | && | *].
  void placeholder_form(u32 b, u32 e, u32 name, Pattern& p) const {
    u32 a = b;
    while (a < e && !T.id(a, "auto")) ++a;
    if (a == e || (T.is(a + 1, Tk::l_paren) && T.id(a - 1, "decltype"))) return;
    bool is_const = false;
    u32 cb = b;
    while (cb < a && cv_keyword(T[cb].s)) is_const = is_const || T.id(cb++, "const");
    u32 ce = a;
    while (ce > cb && cv_keyword(T[ce - 1].s)) is_const = is_const || T.id(--ce, "const");
    std::string op;
    for (u32 k = a + 1; k < e; ++k) {
      if (k == name) continue;
      if (cv_keyword(T[k].s)) {
        is_const = is_const || T.id(k, "const");
        continue;
      }
      if (!(T.is(k, Tk::amp) || T.is(k, Tk::ampamp) || T.is(k, Tk::star)) || !op.empty()) return;
      op = std::string(T[k].s);
    }
    if (op.empty()) p.form = "value";
    else if (op == "&") p.form = is_const ? "clref" : "lref";
    else if (op == "&&" && !is_const) p.form = "rref";
    else if (op == "*") p.form = is_const ? "cptr" : "ptr";
    else return;
    if (cb < ce) {
      const std::string c = T.flat(cb, ce);
      if (const auto lt = c.find('<'); lt != std::string::npos && c.ends_with('>')) {
        p.constraint = c.substr(0, lt);
        p.constraint_args = ", " + c.substr(lt + 1, c.size() - lt - 2);
      } else p.constraint = c;
    }
  }

  Parsed parse_decomposition(u32& i, Pattern& p) {
    const u32 close = T.partner[i];
    if (close == none) return fail(i, "unbalanced '['");
    p.k = Pattern::kind::decomp;
    u32 j = i + 1;
    bool has_rest = false;
    while (j < close) {
      // An element ends at a comma at this level.
      u32 end = j;
      while (end < close && !T.is(end, Tk::comma)) end = T.skip(end);
      Element el;
      u32 dots = none;
      for (u32 k = j; k < end; k = T.skip(k))
        if (T.is(k, Tk::ellipsis)) dots = k;
      if (dots != none) {
        if (dots == j && dots + 1 == end) el.k = Element::kind::rest;
        else if (dots + 1 == end) {
          bool placeholder = false;
          for (u32 k = j; k < dots; ++k)
            if (T.id(k, "auto")) placeholder = true;
          el.text = std::string(T.span(j, dots));
          if (placeholder) {
            el.k = Element::kind::rest_decl;
            el.spec = el.text;
          } else if (dots == j + 1 && T.ident(j) && scope_.type_packs.contains(T[j].s)) el.k = Element::kind::type_pack;
          else el.k = Element::kind::expr_pack;
        } else if (dots + 2 == end && T.ident(dots + 1)) {
          el.k = Element::kind::rest_decl;
          el.spec = std::string(T.span(j, dots));
          el.name = std::string(T[dots + 1].s);
        } else return fail(dots, "unexpected '...' in a decomposition pattern");
        if (el.k == Element::kind::rest || el.k == Element::kind::rest_decl) {
          if (has_rest) return fail(dots, "a decomposition pattern can contain at most one arity-inferred pack");
          has_rest = true;
        }
      } else {
        u32 k = j;
        Pattern sub;
        if (Parsed r = parse_pattern(k, sub); !r.ok) return r;
        if (k != end) return fail(k, "expected ',' or ']' in a decomposition pattern");
        el.pattern = static_cast<u32>(p.kids.size());
        p.kids.push_back(std::move(sub));
      }
      p.elems.push_back(std::move(el));
      j = end < close ? end + 1 : end;
    }
    i = close + 1;
    p.e = i;
    for (const Element& el : p.elems)
      if ((el.k == Element::kind::expr_pack || el.k == Element::kind::type_pack) && p.elems.size() != 1)
        return fail(p.b, "a fixed pack expansion is supported only as the only element of a decomposition pattern");
    return {};
  }

  bool concept_name(std::string_view name) const {
    std::string_view last = name;
    if (auto at = name.rfind("::"); at != std::string_view::npos) last = name.substr(at + 2);
    if (scope_.concepts.contains(last)) return true;
    if (!name.starts_with("std::")) return false;
    return one_of(last, {"same_as", "derived_from", "convertible_to", "common_reference_with", "common_with", "integral",
                         "signed_integral", "unsigned_integral", "floating_point", "assignable_from", "swappable",
                         "destructible", "constructible_from", "default_initializable", "move_constructible",
                         "copy_constructible", "equality_comparable", "totally_ordered", "movable", "copyable",
                         "semiregular", "regular", "invocable", "regular_invocable", "predicate", "range",
                         "viewable_range", "input_range", "forward_range", "sized_range", "contiguous_range",
                         "random_access_range", "bidirectional_range", "output_range", "view"});
  }

  Parsed parse_alternative(u32& i, Pattern& p) {
    const u32 close = T.partner[i];
    if (close == none) return fail(i, "unbalanced '{'");
    p.k = Pattern::kind::alt;
    u32 j = i + 1;
    if (j == close) {
      p.sel = selector::empty;
      i = close + 1;
      p.e = i;
      return {};
    }
    if (T.is(j, Tk::period)) {
      u32 k = j + 1;
      if (!T.ident(k)) return fail(k, "expected a selector name after '.'");
      u32 end = k + 1;
      if (T.is(end, Tk::less)) {
        const u32 te = template_args_end(end);
        if (te == none) return fail(end, "unbalanced '<' in a selector");
        end = te;
      }
      p.sel_text = T.flat(k, end);
      if (T.is(end, Tk::l_brace) || end == close) {
        p.sel = selector::name_only;
        if (end != close) return fail(end, "expected '}' after the selector");
        i = close + 1;
        p.e = i;
        return {};
      }
      if (!T.is(end, Tk::colon)) return fail(end, "expected ':' or '}' after the selector");
      p.sel = selector::name;
      j = end + 1;
    } else {
      // `{ T: P }` or `{ C: P }`: a top-level `:` before the pattern.
      u32 colon = none;
      for (u32 k = j; k < close; k = T.skip(k)) {
        if (T.is(k, Tk::colon)) {
          colon = k;
          break;
        }
        if (T.is(k, Tk::less)) {
          const u32 te = template_args_end(k);
          if (te != none) k = te - 1;
        }
      }
      if (colon != none) {
        const u32 ne = name_end(j);
        const std::string name = T.flat(j, ne < colon && T.is(ne, Tk::less) ? ne : (ne == colon ? colon : ne));
        std::string base = name;
        std::string args;
        if (const auto lt = name.find('<'); lt != std::string::npos) {
          base = name.substr(0, lt);
          args = name.substr(lt + 1, name.size() - lt - 2);
        }
        if (ne == colon && concept_name(base)) {
          p.sel = selector::constraint;
          p.sel_text = base;
          p.sel_args = args.empty() ? "" : ", " + args;
        } else {
          p.sel = selector::type;
          p.sel_text = T.flat(j, colon);
        }
        j = colon + 1;
      }
    }
    Pattern sub;
    if (Parsed r = parse_pattern(j, sub); !r.ok) return r;
    if (j != close) return fail(j, "expected '}' after the pattern");
    p.kids.push_back(std::move(sub));
    i = close + 1;
    p.e = i;
    return {};
  }

  // -------------------------------------------------------------------------------------------
  // Pattern descriptions for the static check (support header, `analyze`).

  std::string describe(const Pattern& p) const {
    switch (p.k) {
      case Pattern::kind::wildcard: return std::format("{}wild", lib);
      case Pattern::kind::value: return std::format("{}value<decltype([] {{ return {}; }})>", lib, collapse(p.text));
      case Pattern::kind::name: return std::format("{}named<decltype({}name<{}>(0))>", lib, lib, collapse(p.text));
      case Pattern::kind::decl: return std::format("{}decl<{}>", lib, collapse(p.text));
      case Pattern::kind::placeholder: return std::format("{}placeholder<decltype([]({}) {{}})>", lib, collapse(p.unnamed));
      case Pattern::kind::binding: {
        std::string s = std::format("{}decomp<", lib);
        for (std::size_t k = 0; k < p.arity; ++k) s += std::format("{}{}wild", k ? ", " : "", lib);
        if (p.pack) s += std::format("{}{}rest", p.arity ? ", " : "", lib);
        return s + ">";
      }
      case Pattern::kind::paren: return describe(p.kids[0]);
      case Pattern::kind::either: {
        std::string s = std::format("{}either<", lib);
        for (std::size_t k = 0; k < p.kids.size(); ++k) s += (k ? ", " : "") + describe(p.kids[k]);
        return s + ">";
      }
      case Pattern::kind::decomp: {
        std::string s = std::format("{}decomp<", lib);
        bool first = true;
        for (const Element& el : p.elems) {
          if (!first) s += ", ";
          first = false;
          switch (el.k) {
            case Element::kind::pattern: s += describe(p.kids[el.pattern]); break;
            case Element::kind::rest: s += std::format("{}rest", lib); break;
            case Element::kind::rest_decl:
              s += std::format("{}rest_placeholder<decltype([]({}) {{}})>", lib, collapse(el.spec));
              break;
            case Element::kind::expr_pack:
              s += std::format("{}value<decltype([] {{ return {}; }})>...", lib, collapse(el.text));
              break;
            case Element::kind::type_pack: s += std::format("{}decl<{}>...", lib, collapse(el.text)); break;
          }
        }
        return s + ">";
      }
      case Pattern::kind::alt: {
        const std::string sub = p.kids.empty() ? std::string() : describe(p.kids[0]);
        switch (p.sel) {
          case selector::projection: return std::format("{}alt<{}>", lib, sub);
          case selector::type: return std::format("{}alt_type<{}, {}>", lib, p.sel_text, sub);
          case selector::constraint:
            return std::format("{}alt_if<decltype([](auto ycxx_t) {{ return {}<typename decltype(ycxx_t)::type{}>; }}), {}>",
                               lib, p.sel_text, p.sel_args, sub);
          case selector::name:
            return std::format("{}alt_named<decltype([](auto ycxx_t) {{ return decltype(ycxx_t)::type::{}{}; }}), {}>", lib,
                               p.sel_text.find('<') != std::string::npos ? "template " : "", p.sel_text, sub);
          case selector::name_only:
            return std::format("{}alt_named_only<decltype([](auto ycxx_t) {{ return decltype(ycxx_t)::type::{}{}; }})>", lib,
                               p.sel_text.find('<') != std::string::npos ? "template " : "", p.sel_text);
          case selector::empty: return std::format("{}alt_empty", lib);
        }
      }
    }
    return std::format("{}opaque", lib);
  }

  // -------------------------------------------------------------------------------------------
  // Lowering patterns: `emit` writes the tests of `p` against `s`, and inside them the
  // continuation `k` with the declarations the pattern introduced.

  std::string text_of(const std::string& text, bool dup) const { return dup ? collapse(text) : text; }

  std::string emit(const Pattern& p, const Subject& s, std::vector<std::string> binds, bool dup, const Ctx& ctx,
                   const Cont& k) {
    const std::string& v = s.var;
    const std::string& S = s.type;
    const std::string test = ctx.constant ? "if constexpr" : "if";
    switch (p.k) {
      case Pattern::kind::wildcard: return k(binds, dup, ctx);
      case Pattern::kind::paren: return emit(p.kids[0], s, std::move(binds), dup, ctx, k);
      case Pattern::kind::value: {
        const std::string f = fresh("f");
        return std::format("if constexpr (constexpr auto {0} = [] {{ return {1}; }}; {2}value_viable<{3}, decltype({0})>) {{\x1f"
                           "{4} ({2}value_test<{3}>({5}, {0})) {{\x1f{6}\x1f}}\x1f}}",
                           f, text_of(p.text, dup), lib, S, test, v, k(binds, dup, ctx));
      }
      case Pattern::kind::name: {
        const std::string n = fresh("n");
        return std::format("if constexpr (constexpr auto {0} = {2}name<{1}>(0); {2}name_viable<{3}, decltype({0})>) {{\x1f"
                           "{4} ({2}name_test<{3}>({5}, {0})) {{\x1f{6}\x1f}}\x1f}}",
                           n, collapse(p.text), lib, S, test, v, k(binds, dup, ctx));
      }
      case Pattern::kind::decl: {
        const std::string q = fresh("q");
        const std::string type = collapse(p.text);
        std::string inner;
        if (p.named) {
          if (ctx.guarded)
            inner += std::format("static_assert({}guarded_init_ok<{}, {}>, \"a guarded declaration pattern must not move "
                                 "from its subject\"); ",
                                 lib, type, S);
          binds.push_back(std::format("{} = {}forward_like<{}>(*{});", text_of(p.decl, dup), lib, S, q));
        } else {
          inner += std::format("static_assert({}omitted_init_ok<{}, {}>, \"the declaration pattern's initialization is "
                               "ill-formed\"); (void){}; ",
                               lib, type, S, q);
        }
        return std::format("if constexpr ({0}decl_viable<{1}, {2}>) {{\x1fif (auto* {3} = {0}decl_ptr<{1}, {2}>({4})) {{\x1f{5}{6}\x1f}}\x1f}}",
                           lib, type, S, q, v, inner, k(binds, dup, ctx));
      }
      case Pattern::kind::placeholder: {
        if (p.named) binds.push_back(std::format("{} = {};", text_of(p.decl, dup), s.fwd));
        if (p.form.empty())
          return std::format("if constexpr ({}placeholder_viable<decltype([]({}) {{}}), {}>) {{\x1f{}\x1f}}", lib, collapse(p.unnamed),
                             S, k(binds, dup, ctx));
        std::string cond = std::format("{}deducible<{}pform::{}, {}>", lib, lib, p.form, S);
        if (!p.constraint.empty())
          cond += std::format(" && {}<{}deduced_t<{}pform::{}, {}>{}>", p.constraint, lib, lib, p.form, S, p.constraint_args);
        return std::format("if constexpr ({}) {{\x1f{}\x1f}}", cond, k(binds, dup, ctx));
      }
      case Pattern::kind::binding: {
        binds.push_back(std::format("{} = {};", text_of(p.decl, dup), s.fwd));
        return std::format("if constexpr ({}{}<{}, {}>) {{\x1f{}\x1f}}", lib, p.pack ? "decomposable_at_least" : "decomposable", S,
                           p.arity, k(binds, dup, ctx));
      }
      case Pattern::kind::either: {
        const std::string o = fresh("o");
        std::string out = std::format("{{\x1f" "bool {} = false;\x1f", o);
        for (std::size_t a = 0; a < p.kids.size(); ++a) {
          const bool d = dup || a > 0;
          Cont mark = [&, o](const std::vector<std::string>& b2, bool d2, const Ctx& c2) {
            return std::format("{} = true; {}", o, k(b2, d2, c2));
          };
          const std::string body = emit(p.kids[a], s, binds, d, ctx, mark);
          out += a == 0 ? body + " " : std::format("if (!{}) {{\x1f{}\x1f}} ", o, body);
        }
        return out + "}";
      }
      case Pattern::kind::decomp: return emit_decomposition(p, s, std::move(binds), dup, ctx, k);
      case Pattern::kind::alt: return emit_alternative(p, s, std::move(binds), dup, ctx, k);
    }
    return {};
  }

  std::string emit_decomposition(const Pattern& p, const Subject& s, std::vector<std::string> binds, bool dup,
                                 const Ctx& ctx, const Cont& k) {
    const std::string& S = s.type;
    std::size_t fixed = 0;
    u32 rest = none;
    for (u32 a = 0; a < p.elems.size(); ++a) {
      if (p.elems[a].k == Element::kind::rest || p.elems[a].k == Element::kind::rest_decl) rest = a;
      else ++fixed;
    }
    if (p.elems.size() == 1 &&
        (p.elems[0].k == Element::kind::expr_pack || p.elems[0].k == Element::kind::type_pack)) {
      const Element& el = p.elems[0];
      const std::string r = fresh("r");
      const std::string elem = std::format("{}element<{}, decltype({})>({})", lib, S, r, r);
      const bool type = el.k == Element::kind::type_pack;
      const std::string count = type ? std::format("{}count_types<{}...>", lib, collapse(el.text))
                                     : std::format("{}count([] {{ return {}; }}...)", lib, collapse(el.text));
      const std::string each =
          type ? std::format("{}decl_static<{}, decltype({})>", lib, collapse(el.text), elem)
               : std::format("{}value_test<decltype({})>({}, [] {{ return {}; }})", lib, elem, r, collapse(el.text));
      return std::format("if constexpr ({0}binding_size<{1}> == {2}) {{\x1f" "auto&& [...{3}] = {4}; "
                         "if {5}((true && ... && {6})) {{\x1f{7}\x1f}}\x1f}}",
                         lib, S, count, r, s.fwd, type ? "constexpr " : "", each, k(binds, dup, ctx));
    }
    std::vector<std::string> names;
    std::string pack;
    for (u32 a = 0; a < p.elems.size(); ++a) {
      if (a == rest) {
        pack = p.elems[a].name.empty() ? fresh("r") : p.elems[a].name;
        names.push_back("..." + pack);
      } else names.push_back(fresh("e"));
    }
    std::string out =
        std::format("if constexpr ({}{}<{}, {}>) {{\x1f", lib, rest == none ? "decomposable" : "decomposable_at_least", S, fixed);
    if (!names.empty()) {
      std::string list;
      for (std::size_t a = 0; a < names.size(); ++a) list += (a ? ", " : "") + names[a];
      out += std::format("auto&& [{}] = {}; ", list, s.fwd);
    }
    std::string close = "\x1f}";
    if (rest != none && p.elems[rest].k == Element::kind::rest_decl) {
      out += std::format("if constexpr ((true && ... && {}placeholder_viable<decltype([]({}) {{}}), decltype({}element<{}, "
                         "decltype({})>({}))>)) {{\x1f",
                         lib, collapse(p.elems[rest].spec), lib, S, pack, pack);
      close += "\x1f}";
    }
    // The elements become subjects, then their patterns run in order.
    std::vector<std::pair<const Pattern*, Subject>> parts;
    for (u32 a = 0; a < p.elems.size(); ++a) {
      if (p.elems[a].k != Element::kind::pattern) continue;
      const std::string v = fresh("v");
      out += std::format("auto&& {} = {}element<{}, decltype({})>({}); ", v, lib, S, names[a], names[a]);
      parts.emplace_back(&p.kids[p.elems[a].pattern], subject_of(v));
    }
    std::function<std::string(std::size_t, std::vector<std::string>, bool, const Ctx&)> chain =
        [&](std::size_t at, std::vector<std::string> b2, bool d2, const Ctx& c2) -> std::string {
      if (at == parts.size()) return k(b2, d2, c2);
      return emit(*parts[at].first, parts[at].second, std::move(b2), d2, c2,
                  [&, at](const std::vector<std::string>& b3, bool d3, const Ctx& c3) { return chain(at + 1, b3, d3, c3); });
    };
    out += chain(0, std::move(binds), dup, ctx);
    return out + close;
  }

  std::string emit_alternative(const Pattern& p, const Subject& s, std::vector<std::string> binds, bool dup,
                               const Ctx& ctx, const Cont& k) {
    const std::string& v = s.var;
    const std::string& S = s.type;
    const std::string K = fresh("k");
    const std::string A = fresh("a");
    const std::string I = fresh("i");
    Ctx inner = ctx;
    inner.expansions += 1;
    std::string sel;
    const bool projects = p.sel != selector::name_only && p.sel != selector::empty;
    const std::string projectable = std::format("{}state_projectable<{}, {}>", lib, S, I);
    const std::string named = std::format("{0}state_number<{1}, {2}>({0}discriminator_t<{1}, {2}>::{3}{4}) == {5}", lib, S, K,
                                          p.sel_text.find('<') != std::string::npos ? "template " : "", p.sel_text, I);
    switch (p.sel) {
      case selector::projection: sel = projectable; break;
      case selector::type:
        sel = std::format("{} && std::is_same_v<{}state_type<{}, {}>, {}>", projectable, lib, S, I, p.sel_text);
        break;
      case selector::constraint:
        sel = std::format("{} && {}<{}state_type<{}, {}>{}>", projectable, p.sel_text, lib, S, I, p.sel_args);
        break;
      case selector::name: sel = projectable + " && " + named; break;
      case selector::name_only: sel = named; break;
      case selector::empty: sel = std::format("{}state_empty<{}, {}>", lib, S, I); break;
    }
    Ctx deeper = inner;
    deeper.expansions += 1;
    std::string body;
    if (projects) {
      const std::string pv = fresh("p");
      body = std::format("auto&& {} = {}project<{}>({}); {}", pv, lib, I, s.fwd,
                         emit(p.kids[0], subject_of(pv), binds, dup, deeper, k));
    } else body = k(binds, dup, deeper);
    std::string closed = std::format(
        "const std::size_t {0} = {1}active<{2}>({3}); template for (constexpr auto {4} : {1}state_range<{5}, {2}>) {{\x1f"
        "if constexpr ({6}) {{\x1fif ({0} == {4}) {{\x1f{7}\x1f}}\x1f}}\x1f}}",
        A, lib, K, v, I, S, sel, body);
    // The open protocol ([P2688R6] §9.2).
    std::string open;
    const std::string r = fresh("r");
    const std::string pv = fresh("p");
    if (p.sel == selector::empty) {
      open = std::format("if ({}open_empty<{}>({})) {{\x1f{}\x1f}}", lib, K, v, k(binds, dup, inner));
    } else if (p.sel == selector::type || (p.sel == selector::projection && p.kids[0].k == Pattern::kind::decl)) {
      const bool cast = p.sel == selector::type;
      const std::string type = cast ? p.sel_text : collapse(p.kids[0].text);
      open = std::format("if (auto&& {0} = {1}open_try_{2}<{3}, {4}>({5}); {0}) {{\x1f" "auto&& {6} = *static_cast<decltype({0})&&>({0}); {7}\x1f}}",
                         r, lib, cast ? "cast" : "init", type, K, s.fwd, pv, emit(p.kids[0], subject_of(pv), binds, dup, inner, k));
    } else {
      open = std::format("static_assert({}always_false<{}>, \"this alternative pattern is not available for an open "
                         "alternative type ([P2688R6] 8.4)\");",
                         lib, K);
    }
    return std::format("template for (constexpr auto {0} : {1}kind_range<{2}>) {{\x1fif constexpr ({0} == 1) {{\x1f{3}\x1f}} else if constexpr ({0} == 2) {{\x1f{4}\x1f}}\x1f}}",
                       K, lib, S, closed, open);
  }

  // -------------------------------------------------------------------------------------------
  // Handlers.

  // Rewrites `break;` and `continue;` that leave an expansion statement of the lowering to
  // assignments of `ctl` and a `break` of the expansion statement.
  std::string reroute_jumps(const std::string& text, const Ctx& ctx) {
    if (ctx.expansions == 0 || ctx.ctl.empty()) return text;
    Tokens toks(text);
    std::vector<std::uint8_t> owned(toks.size() + 1, 0);  // 1: break owned, 2: both owned
    auto mark = [&](u32 b, u32 e, std::uint8_t how) {
      for (u32 k = b; k < e && k < owned.size(); ++k) owned[k] = std::max(owned[k], how);
    };
    for (u32 i = 0; i < toks.size(); ++i) {
      const bool loop = toks.id(i, "for") || toks.id(i, "while");
      if ((loop || toks.id(i, "switch")) && toks.is(i + 1, Tk::l_paren)) {
        u32 body = toks.skip(i + 1);
        u32 end = body;
        if (toks.is(body, Tk::l_brace)) end = toks.skip(body);
        else
          while (end < toks.size() && !toks.is(end, Tk::semi)) end = toks.skip(end);
        mark(body, end + 1, loop ? 2 : 1);
      } else if (toks.id(i, "do")) {
        u32 end = toks.is(i + 1, Tk::l_brace) ? toks.skip(i + 1) : i + 1;
        mark(i + 1, end, 2);
      } else if (toks.is(i, Tk::r_square) && toks.partner[i] != none) {
        // A lambda's body.
        u32 j = i + 1;
        if (toks.is(j, Tk::less)) {
          while (j < toks.size() && !toks.is(j, Tk::greater)) ++j;
          ++j;
        }
        if (toks.is(j, Tk::l_paren)) j = toks.skip(j);
        while (j < toks.size() && !toks.is(j, Tk::l_brace) && !toks.is(j, Tk::semi) && !toks.is(j, Tk::r_paren) &&
               !toks.is(j, Tk::comma))
          j = toks.skip(j);
        if (toks.is(j, Tk::l_brace)) mark(j, toks.skip(j), 2);
      }
    }
    std::string out;
    u32 cursor = 0;
    for (u32 i = 0; i < toks.size(); ++i) {
      const bool brk = toks.id(i, "break") && owned[i] == 0;
      const bool cont = toks.id(i, "continue") && owned[i] < 2;
      if ((brk || cont) && toks.is(i + 1, Tk::semi)) {
        out += text.substr(cursor, toks[i].b - cursor);
        out += std::format("{{\x1f{} = {}; break;\x1f}}", ctx.ctl, brk ? 1 : 2);
        cursor = toks[i + 1].e;
        *ctx.ctl_used = true;
      }
    }
    out += text.substr(cursor);
    return out;
  }

  struct Case {
    Pattern pattern;
    u32 b = 0;              // `case` (or its attributes)
    u32 guard_b = none;     // the guard's tokens inside the parentheses
    u32 guard_e = none;
    u32 handler_b = 0;      // the handler's tokens
    u32 handler_e = 0;
    enum class handler : std::uint8_t { statement, expression, null, assertion, not_return, jump, throw_ } kind =
        handler::statement;
  };

  struct Selection {
    bool constant = false;
    std::vector<std::pair<u32, u32>> subjects;  // token ranges
    bool pack = false;                          // the last subject is a pack expansion
    std::string result_type;
    u32 preamble_b = 0, preamble_e = 0;
    u32 open = 0;  // the `{` of the body
    std::vector<Case> cases;
    u32 end = 0;  // after the closing brace
  };

  // Parses `match [constexpr] ( subjects ) [-> T] { ... }` at `i`, or reports why not.
  std::optional<Selection> parse_selection(u32 i, bool statement, Parsed& err) {
    Selection sel;
    u32 j = i + 1;
    if (T.id(j, "constexpr")) {
      sel.constant = true;
      ++j;
    }
    const u32 close = T.partner[j];
    u32 at = j + 1;
    while (at < close) {
      u32 end = at;
      while (end < close && !T.is(end, Tk::comma)) end = T.skip(end);
      sel.subjects.emplace_back(at, end);
      at = end + 1;
    }
    if (!sel.subjects.empty() && T.is(sel.subjects.back().second - 1, Tk::ellipsis)) {
      sel.pack = true;
    }
    j = close + 1;
    if (T.is(j, Tk::arrow)) {
      u32 b = j + 1;
      u32 e = b;
      while (e < T.size() && !T.is(e, Tk::l_brace)) e = T.skip(e);
      sel.result_type = T.flat(b, e);
      j = e;
    }
    if (!T.is(j, Tk::l_brace) || T.partner[j] == none) {
      err = fail(j, "expected '{' after the subjects of a match selection");
      return std::nullopt;
    }
    const u32 body_end = T.partner[j];
    sel.open = j;
    sel.end = body_end + 1;
    u32 k = j + 1;
    sel.preamble_b = k;
    while (k < body_end && !T.id(k, "case") && !(T.is(k, Tk::l_square) && T.is(k + 1, Tk::l_square))) {
      while (k < body_end && !T.is(k, Tk::semi)) k = T.skip(k);
      ++k;
    }
    sel.preamble_e = std::min(k, body_end);
    while (k < body_end) {
      Case c;
      c.b = k;
      if (T.is(k, Tk::l_square) && T.is(k + 1, Tk::l_square)) k = T.skip(k);
      if (!T.id(k, "case")) {
        err = fail(k, "expected 'case' in a match selection");
        return std::nullopt;
      }
      ++k;
      if (Parsed r = parse_pattern(k, c.pattern); !r.ok) {
        err = r;
        return std::nullopt;
      }
      if (T.id(k, "if")) {
        if (!T.is(k + 1, Tk::l_paren)) {
          err = fail(k + 1, "expected '(' after 'if' in a match case guard");
          return std::nullopt;
        }
        c.guard_b = k + 2;
        c.guard_e = T.partner[k + 1];
        k = c.guard_e + 1;
      }
      if (!T.arrow(k)) {
        err = fail(k, "expected '=>' after the pattern of a match case");
        return std::nullopt;
      }
      k += 2;
      c.handler_b = k;
      if (statement) {
        c.kind = Case::handler::statement;
        c.handler_e = statement_end(k, body_end);
        k = c.handler_e;
      } else {
        if (T.is(k, Tk::semi)) c.kind = Case::handler::null;
        else if (T.id(k, "static_assert")) c.kind = Case::handler::assertion;
        else if (T.is(k, Tk::exclaim) && T.id(k + 1, "return")) c.kind = Case::handler::not_return;
        else if (T.id(k, "return") || T.id(k, "break") || T.id(k, "continue") || T.id(k, "goto") || T.id(k, "co_return"))
          c.kind = Case::handler::jump;
        else if (T.id(k, "throw")) c.kind = Case::handler::throw_;
        else c.kind = Case::handler::expression;
        u32 e = k;
        while (e < body_end && !T.is(e, Tk::semi)) e = T.skip(e);
        c.handler_e = std::min(e + 1, body_end);
        k = c.handler_e;
      }
      sel.cases.push_back(std::move(c));
    }
    return sel;
  }

  // Whether `match` at `i` begins a match selection (§5.6), with its statement/expression form.
  std::optional<bool> selection_at(u32 i, bool statement) const {
    u32 j = i + 1;
    if (T.id(j, "constexpr")) return statement;
    if (!T.is(j, Tk::l_paren) || T.partner[j] == none || T.partner[j] == j + 1) return std::nullopt;
    const u32 close = T.partner[j];
    // `match(E, case P)` is a test, not a selection.
    for (u32 k = j + 1; k < close; k = T.skip(k))
      if (T.is(k, Tk::comma) && T.id(k + 1, "case")) return std::nullopt;
    const u32 after = close + 1;
    if (T.is(after, Tk::l_brace)) {
      if (!statement) return false;
      const u32 first = after + 1;
      if (T.id(first, "case") || (T.is(first, Tk::l_square) && T.is(first + 1, Tk::l_square)) || T.id(first, "using") ||
          T.id(first, "static_assert") || T.id(first, "namespace") || !scope_.match_is_type)
        return true;
      return std::nullopt;
    }
    if (T.is(after, Tk::arrow) && !statement) {
      u32 e = after + 1;
      while (e < T.size() && (T.ident(e) || T.is(e, Tk::coloncolon) || T.is(e, Tk::less) || T.is(e, Tk::greater) ||
                              T.is(e, Tk::greatergreater) || T.is(e, Tk::comma) || T.is(e, Tk::amp) || T.is(e, Tk::ampamp) ||
                              T.is(e, Tk::star) || T.is(e, Tk::int_lit) || T.is(e, Tk::pp_number)))
        ++e;
      if (T.is(e, Tk::l_paren) && T.id(e - 1, "decltype")) e = T.skip(e);
      if (T.is(e, Tk::l_brace) && e > after + 1) return false;
    }
    return std::nullopt;
  }

  std::optional<std::pair<u32, std::string>> try_match(u32 i, u32 limit, bool statement) {
    if (T.is(i + 1, Tk::l_paren) && T.partner[i + 1] != none) {
      const u32 close = T.partner[i + 1];
      for (u32 k = i + 2; k < close; k = T.skip(k))
        if (T.is(k, Tk::comma) && T.id(k + 1, "case")) return lower_test(i, k);
    }
    const auto form = selection_at(i, statement);
    if (!form) return std::nullopt;
    Parsed err;
    auto sel = parse_selection(i, *form, err);
    if (!sel) return report(i, err);
    if (sel->end > limit) return std::nullopt;
    return std::pair{sel->end, *form ? lower_statement(i, *sel, false) : lower_expression(i, *sel)};
  }

  std::optional<std::pair<u32, std::string>> try_return_match(u32 i, u32 limit) {
    const auto form = selection_at(i + 1, false);
    if (!form || *form) return std::nullopt;
    Parsed err;
    auto sel = parse_selection(i + 1, false, err);
    if (!sel) return report(i + 1, err);
    if (!T.is(sel->end, Tk::semi) || sel->end + 1 > limit) return std::nullopt;
    return std::pair{sel->end + 1, lower_statement(i + 1, *sel, true)};
  }

  std::optional<std::pair<u32, std::string>> report(u32 at, const Parsed& err) {
    error(err.at, err.message);
    if (!options_.keep_lines) return std::nullopt;
    // Compile mode: the construct stays as written, after an `#error` on its line.
    const u32 line = T.line_of_offset(T[err.at].b);
    std::string message = err.message;
    std::ranges::replace(message, '"', '\'');
    (void)at;
    error_lines_.emplace_back(line, std::format("P2688R6: {}", message));
    return std::nullopt;
  }

  std::vector<std::pair<u32, std::string>> error_lines_;

  // The subject declarations of a selection; `vars` receives the subject.
  std::string declare_subjects(const Selection& sel, Subject& subject, bool constant) {
    const std::string sv = fresh("s");
    if (constant) {
      if (sel.subjects.size() != 1) return "static_assert(false, \"match constexpr takes one subject\"); ";
      subject = Subject{sv, std::format("decltype(({}))", sv), sv};
      return std::format("static constexpr auto {} = {}; ", sv, rewrite_sub(sel.subjects[0].first, sel.subjects[0].second));
    }
    subject = subject_of(sv);
    if (sel.subjects.size() == 1 && !sel.pack)
      return std::format("auto&& {} = {};\x1f", sv, rewrite_sub(sel.subjects[0].first, sel.subjects[0].second));
    std::string list;
    for (std::size_t a = 0; a < sel.subjects.size(); ++a)
      list += (a ? ", " : "") + rewrite_sub(sel.subjects[a].first, sel.subjects[a].second);
    return std::format("{}product {}{{\x1f{}\x1f}}; ", lib, sv, list);
  }

  std::string rewrite_sub(u32 b, u32 e) {
    if (b >= e) return {};
    return rewrite_range(b, e, false, T[b].b, T[e - 1].e);
  }

  std::string static_check(const Selection& sel, const Subject& s, bool templated) const {
    std::string list;
    for (const Case& c : sel.cases) {
      const std::string d = describe(c.pattern);
      list += ", " + (c.guard_b != none ? std::format("{}guarded<{}>", lib, d) : d);
    }
    const std::string check = std::format("{}analyze<{}, {}{}>()", lib, s.type, templated ? "true" : "false", list);
    if (options_.check_messages) {
      const std::string name = std::format("ycxx_check{}", s.var.substr(s.var.find_first_of("0123456789")));
      return std::format("constexpr auto {} = {};\x1fstatic_assert({}.ok, {});\x1f", name, check, name, name);
    }
    return std::format("static_assert({}.ok, \"the match selection is not exhaustive, has a redundant case, or has a case "
                       "that cannot match\");\x1f",
                       check);
  }

  // The newlines between two byte offsets of the original text, when lines are kept.
  std::string gap(u32 from, u32 to) const {
    if (!options_.keep_lines || from >= to) return {};
    return std::string(static_cast<std::size_t>(std::ranges::count(T.text.substr(from, to - from), '\n')), '\n');
  }

  // The newlines of a case's pattern and the text around its guard (the guard keeps its own).
  std::string pattern_lines(const Case& c) const {
    if (c.guard_b == none) return gap(T[c.b].b, T[c.handler_b].b);
    return gap(T[c.b].b, T[c.guard_b].b) + gap(T[c.guard_e].b, T[c.handler_b].b);
  }

  // Where the text of a selection's cases starts, after its preamble.
  u32 cases_from(const Selection& sel) const {
    return sel.preamble_e > sel.preamble_b ? T[sel.preamble_e - 1].e : T[sel.open].e;
  }

  // A match selection statement, or a match selection expression that a `return` statement
  // returns (`returns`): each handler then returns from the enclosing function.
  std::string lower_statement(u32 at, const Selection& sel, bool returns) {
    if (sel.constant) return lower_constant(at, sel, returns);
    Ctx ctx;
    ctx.templated = scope_.templated[at] != 0;
    ctx.block = scope_.block[at] != 0;
    ctx.constant = sel.constant;
    bool ctl_used = false;
    ctx.ctl = fresh("c");
    ctx.ctl_used = &ctl_used;
    const std::string D = fresh("d");
    Subject s;
    std::string out = "{\x1f";
    out += std::string(T.span(sel.preamble_b, sel.preamble_e)) + " ";
    out += declare_subjects(sel, s, sel.constant);
    out += static_check(sel, s, ctx.templated);
    out += std::format("bool {} = false;\x1f", D);
    std::string cases;
    bool any_value = false;
    u32 pos = cases_from(sel);
    for (const Case& c : sel.cases) {
      Ctx cc = ctx;
      cc.guarded = c.guard_b != none;
      cases += gap(pos, T[c.b].b);
      pos = T[c.handler_e - 1].e;
      const std::string lines = pattern_lines(c);
      std::string handler;
      switch (c.kind) {
        case Case::handler::statement: handler = rewrite_range(c.handler_b, c.handler_e, true, T[c.handler_b].b, T[c.handler_e - 1].e); break;
        case Case::handler::expression:
          any_value = true;
          handler = returns ? std::format("return {};", rewrite_sub(c.handler_b, c.handler_e - 1))
                            : rewrite_sub(c.handler_b, c.handler_e);
          break;
        case Case::handler::null: handler = returns ? "return;" : ";"; break;
        case Case::handler::not_return:
          handler = std::format("(void)({}); std::unreachable();", rewrite_sub(c.handler_b + 2, c.handler_e - 1));
          break;
        default: handler = rewrite_sub(c.handler_b, c.handler_e); break;
      }
      const std::string guard =
          c.guard_b == none ? std::string() : rewrite_range(c.guard_b, c.guard_e, false, T[c.guard_b].b, T[c.guard_e - 1].e);
      Cont k = [&, D, guard, handler, lines](const std::vector<std::string>& binds, bool dup, const Ctx& c2) {
        std::string body = dup ? std::string() : lines;
        for (const std::string& b : binds) body += b + "\x1f";
        const std::string h = reroute_jumps(text_of(handler, dup), c2);
        if (!guard.empty()) body += std::format("if ({}) {{\x1f{} = true;\x1f{}\x1f}}", text_of(guard, dup), D, h);
        else body += std::format("{{\x1f{} = true;\x1f{}\x1f}}", D, h);
        return body;
      };
      std::string test = emit(c.pattern, s, {}, false, cc, k);
      cases += std::format("if (!{}) {{\x1f{}\x1f}}\x1f", D, test);
    }
    out += cases;
    if (returns && any_value) out += std::format("{}unmatched();\x1f", lib);
    if (ctl_used) out += std::format("if ({0} == 1) break; if ({0} == 2) continue; ", ctx.ctl);
    out += "}";
    if (ctl_used) out = std::format("{{\x1fint {} = 0; {}\x1f}}", ctx.ctl, out);
    return out;
  }

  // `match constexpr`: tests and guards are constant expressions, and only the selected
  // handler is instantiated ([P2688R6] §12.4).
  std::string lower_constant(u32 at, const Selection& sel, bool returns) {
    Ctx ctx;
    ctx.templated = scope_.templated[at] != 0;
    ctx.block = true;
    Subject s;
    std::string out = "{\x1f";
    out += std::string(T.span(sel.preamble_b, sel.preamble_e)) + " ";
    out += declare_subjects(sel, s, true);
    std::string chain;
    std::size_t opened = 0;
    for (const Case& c : sel.cases) {
      const std::string guard =
          c.guard_b == none ? std::string() : rewrite_range(c.guard_b, c.guard_e, false, T[c.guard_b].b, T[c.guard_e - 1].e);
      Cont probe = [&, guard](const std::vector<std::string>& binds, bool dup, const Ctx&) {
        std::string body;
        for (const std::string& b : binds) body += b + "\x1f";
        return body + (guard.empty() ? std::string("return true;") : std::format("if ({}) return true;", text_of(guard, dup)));
      };
      Ctx probe_ctx = ctx;
      const std::string test = std::format("[] {{\x1f{} return false;\x1f}}()", emit(c.pattern, s, {}, true, probe_ctx, probe));
      std::string handler;
      switch (c.kind) {
        case Case::handler::statement: handler = rewrite_range(c.handler_b, c.handler_e, true, T[c.handler_b].b, T[c.handler_e - 1].e); break;
        case Case::handler::expression:
          handler = returns ? std::format("return {};", rewrite_sub(c.handler_b, c.handler_e - 1)) : rewrite_sub(c.handler_b, c.handler_e);
          break;
        case Case::handler::null: handler = returns ? "return;" : ";"; break;
        case Case::handler::not_return:
          handler = std::format("(void)({}); std::unreachable();", rewrite_sub(c.handler_b + 2, c.handler_e - 1));
          break;
        default: handler = rewrite_sub(c.handler_b, c.handler_e); break;
      }
      Cont k = [&, handler](const std::vector<std::string>& binds, bool dup, const Ctx&) {
        std::string body;
        for (const std::string& b : binds) body += b + "\x1f";
        return body + "{\x1f" + text_of(handler, dup) + "\x1f}";
      };
      Ctx run = ctx;
      chain += std::format("if constexpr ({}) {{\x1f{}\x1f}} else {{\x1f", test, emit(c.pattern, s, {}, false, run, k));
      ++opened;
    }
    if (ctx.templated)
      chain += std::format("static_assert({}always_false<{}>, \"no case of the match constexpr selection matches\"); ", lib,
                           s.var);
    chain += std::string(opened, '}');
    return out + chain + "\x1f}";
  }

  std::string lower_expression(u32 at, const Selection& sel) {
    Ctx ctx;
    ctx.templated = scope_.templated[at] != 0;
    ctx.block = scope_.block[at] != 0;
    ctx.constant = sel.constant;
    const std::string D = fresh("d");
    Subject s;
    std::string body;
    body += std::string(T.span(sel.preamble_b, sel.preamble_e)) + " ";
    body += declare_subjects(sel, s, sel.constant);
    if (!sel.constant) body += static_check(sel, s, ctx.templated);
    if (sel.constant) {
      // Reuse the statement lowering inside the lambda, with returning handlers.
      body = lower_constant(at, sel, true);
    } else {
      u32 pos = cases_from(sel);
      for (const Case& c : sel.cases) {
        Ctx cc = ctx;
        cc.guarded = c.guard_b != none;
        body += gap(pos, T[c.b].b);
        pos = T[c.handler_e - 1].e;
        const std::string lines = pattern_lines(c);
        std::string handler;
        switch (c.kind) {
          case Case::handler::expression: {
            std::string e = rewrite_sub(c.handler_b, c.handler_e - 1);
            handler = std::format("return {};", e);
            break;
          }
          case Case::handler::null: handler = "return;"; break;
          case Case::handler::assertion: handler = rewrite_sub(c.handler_b, c.handler_e) + " return;"; break;
          case Case::handler::not_return:
            handler = std::format("(void)({}); std::unreachable();", rewrite_sub(c.handler_b + 2, c.handler_e - 1));
            break;
          case Case::handler::throw_: handler = rewrite_sub(c.handler_b, c.handler_e); break;
          case Case::handler::jump:
            error(c.handler_b, "a jump handler in a match selection expression is supported only when a return statement "
                               "returns the expression");
            handler = rewrite_sub(c.handler_b, c.handler_e);
            break;
          case Case::handler::statement: handler = rewrite_sub(c.handler_b, c.handler_e); break;
        }
        const std::string guard =
            c.guard_b == none ? std::string() : rewrite_range(c.guard_b, c.guard_e, false, T[c.guard_b].b, T[c.guard_e - 1].e);
        Cont k = [&, guard, handler, lines](const std::vector<std::string>& binds, bool dup, const Ctx&) {
          std::string out = dup ? std::string() : lines;
          for (const std::string& b : binds) out += b + "\x1f";
          if (!guard.empty()) out += std::format("if ({}) {{\x1f{}\x1f}}", text_of(guard, dup), text_of(handler, dup));
          else out += std::format("{{\x1f{}\x1f}}", text_of(handler, dup));
          return out;
        };
        body += emit(c.pattern, s, {}, false, cc, k) + "\x1f";
      }
    }
    const std::string capture = ctx.block ? "&" : "";
    if (!sel.result_type.empty()) {
      const bool is_void = sel.result_type == "void";
      return std::format("[{}]() -> {} {{\x1f{}{}}}()", capture, sel.result_type, body,
                         is_void || sel.constant ? "" : std::format("{}unmatched(); ", lib));
    }
    if (sel.constant) return std::format("[{}]() -> decltype(auto) {{\x1f{}\x1f}}()", capture, body);
    // A selection with a value-producing handler terminates when nothing matches (§11.2). The
    // type of a `void` handler's call is unknown here: such a selection also terminates.
    bool values = false;
    for (const Case& c : sel.cases) values = values || c.kind == Case::handler::expression;
    return std::format("[{}]() {{\x1f{}{}}}()", capture, body, values ? std::format("{}unmatched(); ", lib) : "");
  }

  // `match(E..., case P)` ([P2688R6] §5.5): `comma` is the `,` before `case`.
  std::optional<std::pair<u32, std::string>> lower_test(u32 i, u32 comma) {
    const u32 close = T.partner[i + 1];
    Selection sel;
    u32 at = i + 2;
    while (at < comma) {
      u32 end = at;
      while (end < comma && !T.is(end, Tk::comma)) end = T.skip(end);
      sel.subjects.emplace_back(at, end);
      at = end + 1;
    }
    if (!sel.subjects.empty() && T.is(sel.subjects.back().second - 1, Tk::ellipsis)) sel.pack = true;
    Pattern pattern;
    u32 k = comma + 2;
    if (Parsed r = parse_pattern(k, pattern); !r.ok) {
      report(i, r);
      return std::nullopt;
    }
    if (k != close) {
      report(i, fail(k, "expected ')' after the pattern of a single-pattern test"));
      return std::nullopt;
    }
    Ctx ctx;
    ctx.templated = scope_.templated[i] != 0;
    ctx.block = scope_.block[i] != 0;
    Subject s;
    std::string body = declare_subjects(sel, s, false);
    body += std::format("static_assert({}viable<{}, {}>, \"the pattern of a single-pattern test is not viable for its "
                        "subject\"); ",
                        lib, s.type, describe(pattern));
    Cont yes = [](const std::vector<std::string>&, bool, const Ctx&) { return std::string("return true;"); };
    body += emit(pattern, s, {}, false, ctx, yes);
    return std::pair{close + 1, std::format("[{}]() -> bool {{\x1f{} return false;\x1f}}()", ctx.block ? "&" : "", body)};
  }

  // -------------------------------------------------------------------------------------------
  // Pattern conditions ([P2688R6] §5.5): `if (case P = E && ...)`, `while`, `for`.

  struct Operand {
    bool pattern = false;
    Pattern p;
    u32 b = 0, e = 0;  // the expression, or the pattern's subject
  };

  std::optional<std::pair<u32, std::string>> try_condition(u32 i, u32 limit) {
    const bool is_if = T.id(i, "if");
    const bool is_for = T.id(i, "for");
    u32 j = i + 1;
    bool constexpr_if = false;
    if (is_if && T.id(j, "constexpr")) {
      constexpr_if = true;
      ++j;
    }
    if (!T.is(j, Tk::l_paren) || T.partner[j] == none) return std::nullopt;
    const u32 close = T.partner[j];
    // The condition: after an init-statement's `;`, and for `for` between the two `;`.
    u32 cb = j + 1;
    u32 ce = close;
    std::vector<u32> semis;
    for (u32 k = j + 1; k < close; k = T.skip(k))
      if (T.is(k, Tk::semi)) semis.push_back(k);
    if (is_for) {
      if (semis.size() != 2) return std::nullopt;
      cb = semis[0] + 1;
      ce = semis[1];
    } else if (!semis.empty()) {
      cb = semis.back() + 1;
    }
    bool has_case = false;
    for (u32 k = cb; k < ce; k = T.skip(k))
      if (T.id(k, "case")) has_case = true;
    if (!has_case) return std::nullopt;
    if (constexpr_if) {
      report(i, fail(i, "a pattern condition in 'if constexpr' is not supported yet"));
      return std::nullopt;
    }
    // Operands of the left-to-right `&&` chain.
    std::vector<Operand> ops;
    u32 k = cb;
    while (k < ce) {
      Operand op;
      if (T.id(k, "case")) {
        op.pattern = true;
        ++k;
        if (Parsed r = parse_pattern(k, op.p); !r.ok) {
          report(i, r);
          return std::nullopt;
        }
        if (!T.is(k, Tk::equal)) {
          report(i, fail(k, "expected '=' after the pattern of a pattern condition"));
          return std::nullopt;
        }
        ++k;
        op.b = k;
        op.e = expression_end(k);
        while (op.e < ce && !T.is(op.e, Tk::ampamp)) op.e = T.skip(op.e);
        k = op.e;
      } else {
        op.b = k;
        u32 e = k;
        while (e < ce && !T.is(e, Tk::ampamp)) e = T.skip(e);
        op.e = e;
        k = e;
      }
      ops.push_back(std::move(op));
      if (T.is(k, Tk::ampamp)) ++k;
    }
    const u32 body_b = close + 1;
    const u32 body_e = statement_end(body_b, limit);
    u32 else_b = none, else_e = none;
    if (is_if && T.id(body_e, "else")) {
      else_b = body_e + 1;
      else_e = statement_end(else_b, limit);
    }
    const u32 end = else_e != none ? else_e : body_e;
    Ctx ctx;
    ctx.templated = scope_.templated[i] != 0;
    ctx.block = true;
    bool ctl_used = false;
    ctx.ctl = fresh("c");
    ctx.ctl_used = &ctl_used;
    const std::string ok = fresh("ok");
    const std::string body = rewrite_range(body_b, body_e, true, T[body_b].b, T[body_e - 1].e);
    std::function<std::string(std::size_t, std::vector<std::string>, bool, const Ctx&)> chain =
        [&](std::size_t at, std::vector<std::string> binds, bool dup, const Ctx& c) -> std::string {
      std::string out;
      for (const std::string& b : binds) out += b + "\x1f";
      if (at == ops.size()) return out + std::format("{} = true; {}", ok, reroute_jumps(text_of(body, dup), c));
      const Operand& op = ops[at];
      if (!op.pattern)
        return out + std::format("if ({}) {{\x1f{}\x1f}}", text_of(rewrite_sub(op.b, op.e), dup), chain(at + 1, {}, dup, c));
      const std::string sv = fresh("s");
      const Subject s = subject_of(sv);
      out += std::format("{{\x1f" "auto&& {} = {}; ", sv, text_of(rewrite_sub(op.b, op.e), dup));
      out += std::format("static_assert({}viable<{}, {}>, \"the pattern of a pattern condition is not viable for its "
                         "subject\"); ",
                         lib, s.type, describe(op.p));
      out += emit(op.p, s, {}, dup, c, [&, at](const std::vector<std::string>& b2, bool d2, const Ctx& c2) {
        return chain(at + 1, b2, d2, c2);
      });
      return out + "\x1f}";
    };
    std::string out;
    const std::string init = is_for ? std::string(T.span(j + 1, semis[0] + 1))
                                    : (semis.empty() ? std::string() : std::string(T.span(j + 1, semis.back() + 1)));
    const std::string incr = is_for ? std::string(T.span(semis[1] + 1, close)) : std::string();
    const std::string cond = chain(0, {}, false, ctx);
    if (is_if) {
      out = std::format("{{\x1f{}\x1f" "bool {} = false;\x1f{}\x1f", init, ok, cond);
      if (else_b != none)
        out += std::format("if (!{}) {{\x1f{}\x1f}} ", ok, rewrite_range(else_b, else_e, true, T[else_b].b, T[else_e - 1].e));
      if (ctl_used) out += std::format("if ({0} == 1) break; if ({0} == 2) continue; ", ctx.ctl);
      out += "}";
    } else {
      // `continue` in the body reaches the increment of a `for`.
      out = std::format("{{\x1f{} for (;; {}) {{\x1f" "bool {} = false;\x1f{}\x1f" "if (!{}) break;\x1f", is_for ? init : "", incr, ok, cond, ok);
      if (ctl_used) out += std::format("if ({0} == 1) break; if ({0} == 2) continue; ", ctx.ctl);
      out += "} }";
    }
    if (ctl_used) out = std::format("{{\x1fint {} = 0; {}\x1f}}", ctx.ctl, out);
    return std::pair{end, out};
  }

public:
  // Compile mode: the `#error` lines for constructs that could not be lowered.
  std::string with_errors(std::string text) const {
    if (error_lines_.empty() || !options_.keep_lines) return text;
    std::string head;
    for (const auto& [line, message] : error_lines_) head += line_directive(line) + std::format("#error {}\n", message);
    head += line_directive(1);
    return head + text;
  }
};

}  // namespace

Result restore(std::string_view text) {
  Result r;
  std::string out;
  std::size_t at = 0;
  constexpr std::string_view open = "/*<p2688r6>", mid = "</p2688r6>*/", close = "/*</p2688r6>*/";
  while (true) {
    const std::size_t b = text.find(open, at);
    if (b == std::string_view::npos) break;
    const std::size_t m = text.find(mid, b + open.size());
    const std::size_t e = m == std::string_view::npos ? m : text.find(close, m + mid.size());
    if (e == std::string_view::npos) {
      const u32 line = static_cast<u32>(std::ranges::count(text.substr(0, b), '\n')) + 1;
      r.diagnostics.push_back(Diagnostic{static_cast<u32>(b), line, 1, "unterminated rewritten construct"});
      break;
    }
    out += text.substr(at, b - at);
    std::string original(text.substr(b + open.size(), m - b - open.size()));
    for (std::size_t k = 0; (k = original.find("*\\/", k)) != std::string::npos; k += 2) original.replace(k, 3, "*/");
    out += original;
    at = e + close.size();
    r.changed = true;
  }
  out += text.substr(at);
  // The support include, and the spellings of `std::alternative_traits` and `alternative_info`.
  const std::string include = std::format("#include <{}>  // <p2688r6/>\n", p2688_support_header);
  if (const std::size_t k = out.find(include); k != std::string::npos) {
    out.erase(k, include.size());
    r.changed = true;
  }
  for (std::string_view name : {"alternative_traits", "alternative_info"}) {
    const std::string from = std::format("ycxx::p2688::{}", name);
    for (std::size_t k = 0; (k = out.find(from, k)) != std::string::npos;) {
      out.replace(k, from.size(), std::format("std::{}", name));
      r.changed = true;
    }
  }
  r.text = std::move(out);
  return r;
}

Result rewrite_p2688(std::string_view text, const Options& options) {
  // A file that never says `match`, `case` or `alternative_` needs no rewriting.
  if (text.find("match") == std::string_view::npos && text.find("alternative_") == std::string_view::npos)
    return Result{std::string(text), false, {}};
  Rewriter rw(text, options);
  Result r = rw.run();
  if (options.keep_lines && !r.diagnostics.empty()) {
    r.text = rw.with_errors(std::move(r.text));
    r.changed = true;
  }
  return r;
}

}  // namespace ycxx::proposals
