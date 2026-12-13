// ycxx.items: the item splitter (#18; query-engine.md §B1.2, ast.md §3.1, §4.1). A token-level
// pre-pass cuts a region's tokens into items before parsing: depth-0 `;`, a function body's `}`,
// `template<…>` heads attached to what follows, and nested item lists for namespaces, linkage
// specifications, export blocks and class bodies. Each item gets a skeleton (its kind, declared
// names, spelled qualifier, template depth, body) and an id that excludes bodies and positions.
//
// The parser confirms the boundaries; a disagreement is a splitter bug, never a soundness issue,
// because the parser works from the item sequence (§B1.2).
//
// Seams:
// - Ids are 128-bit fingerprints. The `items` and `tokens` interners (ast.md §9, placeholders in
//   ycxx.ast) turn them into `ItemId`/`BodyId` handles; `Item` holds what they need.
// - The occurrence salt of §B1.2 is a function of the prefix, so it is added where prefixes exist
//   (#16), not here.
// - Child regions inside an item (`enum E { #include "v.h" };`) are flattened by `region_items`
//   once `pp` has includes (M1).
export module ycxx.items;

import std;
import ycxx.engine;
export import ycxx.pp;

export namespace ycxx::items {

using lex::Tk;
using lex::Tok;
using lex::u32;
using lex::u8;

constexpr Tk attribute_closer(Tk token) {
  switch (token) {
  case Tk::l_square: return Tk::r_square;
  case Tk::l_paren: return Tk::r_paren;
  case Tk::l_brace: return Tk::r_brace;
  case Tk::l_splice: return Tk::r_splice;
  default: return Tk::eof;
  }
}

// Find a standard attribute's outer `]]` even when the argument is malformed. The parser
// checks [dcl.attr.grammar] separately, so delimiter recovery cannot hide the declaration.
std::optional<u32> standard_attribute_end(const pp::Region& region, u32 open, u32 limit) {
  std::vector<Tk> closing;
  for (u32 i = open + 2; i < limit; ++i) {
    const Tk token = region.tokens[i].kind;
    if (const Tk close = attribute_closer(token); close != Tk::eof) {
      closing.push_back(close);
    } else if (token == Tk::r_square || token == Tk::r_paren || token == Tk::r_brace || token == Tk::r_splice) {
      const auto matched = std::find(closing.rbegin(), closing.rend(), token);
      if (matched != closing.rend()) closing.erase(std::prev(matched.base()), closing.end());
      else if (token == Tk::r_square && i + 1 < limit && region.tokens[i + 1].kind == Tk::r_square) return i + 2;
      else if (closing.empty() && (token == Tk::r_brace || token == Tk::r_paren)) return std::nullopt;
    } else if (token == Tk::semi && closing.empty()) {
      return std::nullopt;
    }
  }
  return std::nullopt;
}

struct LiteralOperatorId {
  std::string_view suffix;
  u32 end;  // the first token after the id
};

// [over.literal]: an empty ordinary string, with its suffix attached or written as an identifier.
std::optional<LiteralOperatorId> literal_operator_id(const pp::Region& r, u32 begin, u32 limit) {
  if (begin + 1 >= limit || r.tokens[begin].kind != Tk::kw_operator || r.tokens[begin + 1].kind != Tk::string_lit)
    return std::nullopt;
  const lex::Literal& l = r.literal(r.tokens[begin + 1]);
  if (l.bad || l.encoding != lex::Encoding::ordinary || !l.units.empty()) return std::nullopt;
  u32 end = begin + 2;
  while (end < limit && r.tokens[end].has(lex::tok_flag::continued)) ++end;
  if (l.ud_suffix != lex::no_name) return LiteralOperatorId{r.names[l.ud_suffix], end};
  if (end < limit && r.tokens[end].kind == Tk::identifier) return LiteralOperatorId{r.name(r.tokens[end]), end + 1};
  return std::nullopt;
}

enum class ItemKind : u8 {
  empty,           // `;`
  declaration,     // a declaration ending in `;`: variables, function declarations, aliases, …
  function,        // a function definition: declaration part and body
  class_def,       // a class-specifier, with its members as nested items, and its declarators
  enum_def,        // an enum-specifier, and its declarators
  namespace_def,   // `namespace N { … }`, members nested
  linkage_block,   // `extern "C" { … }`, members nested
  export_block,    // `export { … }`, members nested
  module_directive, // a phase-4 module or import directive
  access_spec,     // `public:` in a class
  consteval_block, // `consteval { … }` ([dcl.pre]); the compound statement is its body
  stray,           // tokens that start no item (an unmatched `}`)
};

// What a declared name is, as far as tokens tell (ast.md §3.1).
namespace name_flag {
inline constexpr u8 type = 1;        // a class, enum, typedef or alias name
inline constexpr u8 template_ = 2;   // declared by a template
inline constexpr u8 namespace_ = 4;  // a namespace name
inline constexpr u8 unknown = 8;     // a using-declaration's name: unknown until lookup
inline constexpr u8 definition = 16; // the declaration is a definition
inline constexpr u8 friend_ = 32;    // a friend declaration: indexed apart ([class.friend])
inline constexpr u8 enumerator = 64; // an unscoped enumerator, declared into the enclosing scope
inline constexpr u8 specialization = 128;  // an explicit specialization's: no name lookup finds ([temp.expl.spec])
}  // namespace name_flag

// One name an item declares, in token order; its ordinal is its `DeclOrd` number (ast.md §4.1).
struct DeclName {
  std::string name;  // empty for an unnamed class head, otherwise the spelling used for lookup
  u32 offset = 0;    // of its token, relative to the item's first token
  u32 ordinal = 0;
  u8 flags = 0;
  bool member_elaborated_candidate = false;  // a possible namespace binding, confirmed by sema
  bool anonymous_union_candidate = false;    // a possible variant binding, confirmed by sema
  bool operator==(const DeclName&) const = default;
};

inline constexpr u32 none = 0xffffffffu;

enum class ModuleDirectiveKind { declaration, import, global_fragment, private_fragment };

struct ModuleDirectiveSyntax {
  ModuleDirectiveKind kind;
  bool exported;
  std::string name;
  u32 end;
  bool header_name = false;
};

std::optional<ModuleDirectiveSyntax> module_directive(const pp::Region& region, u32 begin);

struct Item {
  ItemKind kind = ItemKind::declaration;
  u32 begin = 0;  // the item's tokens in the region: [begin, end)
  u32 end = 0;
  u32 gnu_extension_tokens = 0;  // leading declaration markers included in [begin, end)
  // A function's body ([dcl.fct.def.general] function-body: a ctor-initializer and compound
  // statement, a function-try-block, `= default;` or `= delete…;`), or a consteval block's
  // compound statement: [body_begin, body_end). Empty when body_begin == body_end.
  u32 body_begin = 0;
  u32 body_end = 0;
  // The braces of a class, enum, namespace, linkage or export block: [brace_begin, brace_end),
  // from `{` to after `}`. Empty when equal.
  u32 brace_begin = 0;
  u32 brace_end = 0;
  u32 typedef_linkage_name = none;  // the token naming an unnamed class or enum ([dcl.typedef])
  u32 template_depth = 0;  // the number of template-heads
  bool specialization = false;  // `template<>`: an explicit specialization ([temp.expl.spec])
  // `extern template declaration` or `template declaration`, with no template-head: an explicit
  // instantiation ([temp.explicit]). It introduces no name ([temp.explicit]/5).
  bool explicit_instantiation = false;
  // A deduction-guide ([temp.deduct.guide]): the template-name it is for. It declares no name
  // lookup finds; empty for any other item.
  std::string deduction_guide;
  // The spelled nested-name-specifier of the first declarator (`N::S::` in `void N::S::f()`), as
  // region tokens [qualifier_begin, qualifier_end).
  u32 qualifier_begin = 0;
  u32 qualifier_end = 0;
  std::vector<DeclName> names;
  std::vector<u32> members;  // nested items, by index
  u32 parent = none;
  // A local class or enumeration: the item whose body or initializer holds its definition,
  // which is also its parent. Its tokens stay inside that item's, and
  // the declarators after its `}` belong to that item (docs/design/local-classes.md).
  u32 local_owner = none;
  bool anonymous_union_variable = false;  // the unnamed union type and its unnamed object ([class.union.anon])
  std::string scope;  // the syntactic scope path: enclosing namespaces and classes, `::`-joined
  u32 unnamed_type_ordinal = none;  // the class scope's unnamed types in declaration order (Itanium §5.1.5.5)
  u32 ordinal = 0;    // earlier siblings with the same scope and declaration-part tokens
  Fp128 id;           // §B1.2: file identity, scope path, declaration-part tokens, ordinal
  Fp128 body;         // the body's tokens; zero without a body
  bool operator==(const Item&) const = default;

  u32 declaration_begin() const { return begin + gnu_extension_tokens; }
  bool has_body() const { return body_end > body_begin; }
  // The number of tokens in the declaration part (ast.md §3.1): everything but the body.
  u32 decl_length() const { return end - begin - (body_end - body_begin); }
};

// The item tree of a region, preorder: an item's members follow it.
struct Items {
  std::vector<Item> items;
  std::vector<u32> top;  // the region's own item list
  bool operator==(const Items&) const = default;
};

// The fingerprint of a token for identity: its kind and content, not its whitespace flags or
// alternative spelling.
void hash_token(Hasher& h, const pp::Region& r, Tok t);

// Splits a region. `file` is the file's identity in item ids.
Items split(const pp::Region& r, Fp128 file);

// `region_items` (§B1.3), keyed by file until regions are content-addressed handles.
struct RegionItems {
  using Key = pp::FileId;
  using Value = Items;
  static engine::query_task<Value> run(engine::Ctx& cx, Key file);
  static engine::SourceSpan trace_span(const engine::Db& db, Key file) { return pp::file_span(db, file); }
};

}  // namespace ycxx::items

namespace ycxx::items {

// `__remove_cv` and the other type-transforming built-ins at token `j`: a type specifier with its
// operand in parentheses (docs/EXTENSIONS.md), not a declarator-id.
bool is_transform_trait(const pp::Region& r, u32 j) {
  if (j >= r.tokens.size() || r.tokens[j].kind != Tk::identifier) return false;
  const lex::TypeTraitInfo* t = lex::type_trait(r.name(r.tokens[j]));
  return t && t->transforms;
}

// `__is_same` and the other `bool` type-trait built-ins at token `j`: a primary-expression with its
// operands in parentheses (docs/EXTENSIONS.md), as in a requires-clause.
bool is_value_trait(const pp::Region& r, u32 j) {
  if (j >= r.tokens.size() || r.tokens[j].kind != Tk::identifier) return false;
  const lex::TypeTraitInfo* t = lex::type_trait(r.name(r.tokens[j]));
  return t && !t->transforms;
}

using namespace lex;

bool is_class_key(Tk k) { return k == Tk::kw_class || k == Tk::kw_struct || k == Tk::kw_union; }

class Splitter {
public:
  Splitter(const pp::Region& r, Items& out) : r_(r), out_(out) {}

  // Splits items until `}` (not consumed) or the end, into `list`.
  void list(u32 parent, const std::string& scope, std::vector<u32>& list) {
    u32 unnamed_types = 0;
    while (kind(i_) != Tk::eof && kind(i_) != Tk::r_brace) list.push_back(item(parent, scope, unnamed_types));
  }
  // At the top level an unmatched `}` is a stray item.
  void top() {
    for (;;) {
      list(none, "", out_.top);
      if (kind(i_) == Tk::eof) break;
      u32 k = add(none, "");
      at(k).kind = ItemKind::stray;
      at(k).begin = i_;
      at(k).end = ++i_;
      out_.top.push_back(k);
    }
  }

private:
  Tk kind(u32 j) const { return j < r_.tokens.size() ? r_.tokens[j].kind : Tk::eof; }
  bool is_name(u32 j, std::string_view s) const { return kind(j) == Tk::identifier && r_.name(r_.tokens[j]) == s; }
  bool transform_trait(u32 j) const { return is_transform_trait(r_, j); }
  Item& at(u32 k) { return out_.items[k]; }
  u32 add(u32 parent, const std::string& scope) {
    Item it;
    it.parent = parent;
    it.scope = scope;
    out_.items.push_back(std::move(it));
    return static_cast<u32>(out_.items.size() - 1);
  }

  // After the group opening at `j`. When a close is required, return `none` on a mismatch
  // or at eof. A lookahead for a simple braced initializer also stops at a nested brace or semicolon.
  u32 match(u32 j, bool require_close = false, bool stop_at_nested_brace_or_semi = false) const {
    Tk open = kind(j);
    if (!require_close && open == Tk::l_square && kind(j + 1) == Tk::l_square)
      if (auto end = standard_attribute_end(r_, j, u32(r_.tokens.size()))) return *end;
    Tk close = open == Tk::l_paren ? Tk::r_paren : open == Tk::l_square ? Tk::r_square : Tk::r_brace;
    std::vector<Tk> stack{close};
    for (++j; kind(j) != Tk::eof; ++j) {
      Tk k = kind(j);
      if (stop_at_nested_brace_or_semi && (k == Tk::l_brace || k == Tk::semi)) return none;
      if (!require_close && k == Tk::l_square && kind(j + 1) == Tk::l_square)
        if (auto end = standard_attribute_end(r_, j, u32(r_.tokens.size()))) {
          j = *end - 1;
          continue;
        }
      if (k == Tk::l_paren) stack.push_back(Tk::r_paren);
      else if (k == Tk::l_square) stack.push_back(Tk::r_square);
      else if (k == Tk::l_brace) stack.push_back(Tk::r_brace);
      else if (k == Tk::r_paren || k == Tk::r_square || k == Tk::r_brace) {
        if (require_close && stack.back() != k) return none;
        // A mismatched closer ends every group up to its own.
        while (!stack.empty() && stack.back() != k) stack.pop_back();
        if (!stack.empty()) stack.pop_back();
        if (stack.empty()) return j + 1;
      }
    }
    return require_close ? none : j;
  }
  // After `<…>`: angle brackets balance outside bracket groups ([temp.names]). When a
  // close is required, return `none` if the groups or the angles do not balance.
  u32 match_angle(u32 j, bool require_close = false) const {
    int depth = 0;
    for (; kind(j) != Tk::eof; ++j) {
      Tk k = kind(j);
      if (k == Tk::l_paren || k == Tk::l_square || k == Tk::l_brace) {
        u32 end = match(j, require_close);
        if (end == none) return none;
        j = end - 1;
      } else if (k == Tk::less) {
        ++depth;
      } else if (k == Tk::greater || k == Tk::greatergreater) {
        depth -= k == Tk::greater ? 1 : 2;
        if (depth <= 0) return require_close && depth < 0 ? none : j + 1;
      } else if (k == Tk::semi || k == Tk::r_brace) {
        break;
      } else if (require_close && (k == Tk::r_paren || k == Tk::r_square)) {
        return none;
      }
    }
    return require_close ? none : j;
  }

  // A complete base cannot end in either of these prefixes before its class body.
  // Recognize a direct braced conversion at the start of a template argument list.
  u32 braced_base_argument_end(u32 open) const {
    if (open < 3) return none;
    const Tk type = kind(open - 1);
    const bool direct = (type == Tk::kw_int || type == Tk::identifier) &&
                        kind(open - 2) == Tk::less && kind(open - 3) == Tk::identifier;
    const bool qualified = type == Tk::identifier && open >= 6 && kind(open - 2) == Tk::coloncolon &&
                           kind(open - 3) == Tk::identifier && kind(open - 4) == Tk::kw_typename &&
                           kind(open - 5) == Tk::less && kind(open - 6) == Tk::identifier;
    if (!direct && !qualified) return none;
    // Stopping at the next opening brace keeps successive lookaheads disjoint.
    const u32 end = match(open, /*require_close=*/true, /*stop_at_nested_brace_or_semi=*/true);
    const Tk next = kind(end);
    return next == Tk::greater || next == Tk::greatergreater ? end : none;
  }

  u32 item(u32 parent, const std::string& scope, u32& unnamed_types);
  void general(u32 k, u32& unnamed_types);
  void local_types(u32 k, u32 from, u32 to);
  // Only a declarator of the class or enum type itself can give it a name. A simple
  // identifier can be parenthesized and attributed, but it has no ptr or noptr modifiers.
  u32 typedef_linkage_name(u32 begin) const {
    auto direct_name = [&](this auto&& direct, u32 at, u32 end) -> u32 {
      u32 name = none;
      if (kind(at) == Tk::identifier) {
        name = at++;
      } else if (kind(at) == Tk::l_paren) {
        const u32 close = match(at, true);
        if (close == none || close > end) return none;
        name = direct(at + 1, close - 1);
        at = close;
      }
      while (at < end) {
        if (kind(at) == Tk::l_square && kind(at + 1) == Tk::l_square) at = match(at);
        else if (is_name(at, "__attribute__") && kind(at + 1) == Tk::l_paren) at = match(at + 1);
        else break;
      }
      return at == end ? name : none;
    };
    for (u32 at = begin;;) {
      const Tk token = kind(at);
      if (token == Tk::semi || token == Tk::comma) {
        if (const u32 name = direct_name(begin, at); name != none) return name;
        if (token == Tk::semi) return none;
        begin = ++at;
      } else if (token == Tk::eof || token == Tk::r_brace) {
        return none;
      } else if (token == Tk::l_paren || token == Tk::l_square || token == Tk::l_brace) {
        at = match(at);
      } else if (token == Tk::less && at > begin && kind(at - 1) == Tk::identifier) {
        const u32 close = match_angle(at, true);
        at = close == none ? at + 1 : close;
      } else {
        ++at;
      }
    }
  }
  // The `{` of a class-specifier whose class-key is at `key`, before `to`, or `none`: attributes,
  // an unqualified name or none, `final`, then the braces or a base-clause ([class.pre]). An
  // elaborated-type-specifier (`struct S s{1};`, `struct S* p;`) is none.
  u32 local_class_open(u32 key, u32 to) const {
    u32 n = key + 1;
    auto attributes = [&] {
      for (;;) {
        if (kind(n) == Tk::l_square && kind(n + 1) == Tk::l_square) n = match(n);
        else if ((kind(n) == Tk::kw_alignas || is_name(n, "__attribute__") || is_name(n, "__declspec")) &&
                 kind(n + 1) == Tk::l_paren) n = match(n + 1);
        else return;
      }
    };
    attributes();
    if (kind(n) == Tk::identifier && !(is_name(n, "final") && (kind(n + 1) == Tk::l_brace || kind(n + 1) == Tk::colon))) {
      if (kind(n + 1) == Tk::coloncolon || kind(n + 1) == Tk::less) return none;
      ++n;
    }
    if (is_name(n, "final")) ++n;
    if (n >= to) return none;
    if (kind(n) == Tk::l_brace) return n;
    if (kind(n) != Tk::colon) return none;
    // A base-clause, up to the class's `{` ([class.derived.general]).
    for (++n; n < to; ++n) {
      Tk t = kind(n);
      if (t == Tk::l_brace) return n;
      if (t == Tk::semi || t == Tk::r_brace || t == Tk::r_paren || t == Tk::r_square || t == Tk::eof) return none;
      if (t == Tk::l_paren || t == Tk::l_square) n = match(n) - 1;
      else if (t == Tk::less) {
        u32 e = match_angle(n, true);
        if (e == none) return none;
        n = e - 1;
      }
    }
    return none;
  }
  u32 ctor_initializer(u32 j);
  u32 past_gnu_attributes(u32 n) const {
    while (is_name(n, "__attribute__") && kind(n + 1) == Tk::l_paren) n = match(n + 1);
    return n;
  }
  bool anonymous_union_ends(u32 after) const {
    after = past_gnu_attributes(after);
    if (kind(after) == Tk::kw_static) after = past_gnu_attributes(after + 1);
    return kind(after) == Tk::semi;
  }

  // Whether the tokens between a class-key and `{` are a class-head ([class.pre]): attributes,
  // one (qualified, possibly template) name, `final`; not `struct S s{1}`.
  bool is_class_head(u32 key, u32 open) const {
    bool named = false;
    for (u32 n = key + 1; n < open; ++n) {
      Tk t = kind(n);
      if (t == Tk::l_square || ((t == Tk::kw_alignas || is_name(n, "__attribute__")) && kind(n + 1) == Tk::l_paren)) {
        n = match(t == Tk::l_square ? n : n + 1) - 1;
      } else if (t == Tk::kw_class && kind(key) == Tk::kw_enum && n == key + 1) {
        // `enum class`
      } else if (t == Tk::kw_struct && kind(key) == Tk::kw_enum && n == key + 1) {
      } else if (t == Tk::identifier) {
        if (named && kind(n - 1) != Tk::coloncolon) {
          if (kind(key) == Tk::kw_enum) return false;
          // Keep a repeated property in the class-head for its semantic diagnostic.
          while (n < open && is_name(n, "final")) ++n;
          return n == open;
        }
        named = true;
      } else if (t == Tk::less) {
        n = angle_end(n) - 1;
      } else if (t != Tk::coloncolon) {
        return false;
      }
    }
    return true;
  }
  // After template arguments starting at the `<` at `j`.
  u32 angle_end(u32 j) const { return match_angle(j); }
  // Splits the member list in the braces at `open` into `k`'s members; returns the index after `}`.
  u32 nested(u32 k, u32 open, const std::string& scope);
  // The name a class-head declares: the last identifier outside template arguments, attributes
  // and `final` ([class.pre]); empty for an unnamed class.
  u32 class_name_token(u32 key, u32 end) const {
    u32 at = 0;
    int angle = 0;
    for (u32 n = key + 1; n < end; ++n) {
      Tk t = kind(n);
      if (t == Tk::l_square || t == Tk::l_paren || t == Tk::l_brace) n = match(n) - 1;
      else if (kind(key) != Tk::kw_enum && is_name(n, "__attribute__") && kind(n + 1) == Tk::l_paren)
        n = match(n + 1) - 1;
      else if (t == Tk::less) ++angle;
      else if (t == Tk::greater) --angle;
      else if (t == Tk::greatergreater) angle -= 2;
      else if (t == Tk::colon && angle <= 0) break;
      else if (t == Tk::identifier && angle <= 0 &&
               (!is_name(n, "final") || (kind(key) != Tk::kw_enum && (at == 0 || kind(n - 1) == Tk::coloncolon))))
        at = n;
    }
    return at;
  }
  // The `<` that opens the template argument list a qualifier's `>` or `>>` at `close` ends, after
  // its template name (`O<T>` in `O<T>::I`), or `none`.
  u32 qualifier_angle_open(u32 close) const {
    if (kind(close) != Tk::greater && kind(close) != Tk::greatergreater) return none;
    for (u32 j = close; j >= 2; --j) {
      const Tk k = kind(j - 1);
      if (k == Tk::semi || k == Tk::l_brace || k == Tk::r_brace) break;
      if (k == Tk::less && kind(j - 2) == Tk::identifier && match_angle(j - 1, true) == close + 1) return j - 1;
    }
    return none;
  }
  // The scope a class's members are in: its name, and the template arguments of a specialization
  // (`X<T*>`), so a partial or explicit specialization's members are not its template's.
  std::string class_scope(u32 name, u32 end) const {
    std::string r(r_.name(r_.tokens[name]));
    // A qualified class-head-name (`O::I`, `O<T>::I`, [class.pre]/3): the members are I's, not
    // those of a namespace-scope class I nor of another class's member class I (#1892).
    for (u32 n = name; n >= 2 && kind(n - 1) == Tk::coloncolon;) {
      if (kind(n - 2) == Tk::identifier) {
        r = std::string(r_.name(r_.tokens[n - 2])) + "::" + r;
        n -= 2;
        continue;
      }
      const u32 open = qualifier_angle_open(n - 2);
      if (open == none) break;
      std::string args;
      for (u32 j = open; j < n - 1; ++j) args += r_.spelling(r_.tokens[j]);
      r = std::string(r_.name(r_.tokens[open - 1])) + args + "::" + r;
      n = open - 1;
    }
    if (kind(name + 1) == Tk::less)
      for (u32 n = name + 1, close = match_angle(name + 1); n < close && n < end; ++n) r += r_.spelling(r_.tokens[n]);
    return r;
  }

  const pp::Region& r_;
  Items& out_;
  u32 i_ = 0;

};

u32 Splitter::item(u32 parent, const std::string& scope, u32& unnamed_types) {
  u32 k = add(parent, scope);
  u32 j = i_;
  at(k).begin = j;
  // GNU `__extension__` before a declaration or member-declaration (docs/EXTENSIONS.md).
  while (kind(j) == Tk::kw___extension__) ++j;
  at(k).gnu_extension_tokens = j - i_;
  if (auto directive = module_directive(r_, j)) {
    at(k).kind = ItemKind::module_directive;
    at(k).end = i_ = directive->end;
    return k;
  }
  if (kind(j) == Tk::semi || (kind(j) == Tk::omp_directive &&
      r_.openmp_directives[r_.tokens[j].payload].name() == "requires")) {
    at(k).kind = ItemKind::empty;
    at(k).end = i_ = j + 1;
    return k;
  }
  // Attributes and `export` before the declaration.
  for (;;) {
    if (kind(j) == Tk::l_square && kind(j + 1) == Tk::l_square) j = match(j);
    else if (kind(j) == Tk::kw_alignas && kind(j + 1) == Tk::l_paren) j = match(j + 1);
    else break;
  }
  if (kind(j) == Tk::kw_export) {
    if (kind(j + 1) == Tk::semi) {
      at(k).kind = ItemKind::empty;
      at(k).end = i_ = j + 2;
      return k;
    }
    if (kind(j + 1) == Tk::l_brace) {
      at(k).kind = ItemKind::export_block;
      at(k).end = nested(k, j + 1, scope);
      return k;
    }
    ++j;
  }
  if (kind(j) == Tk::kw_extern && kind(j + 1) == Tk::string_lit) {
    u32 s = j + 1;
    while (kind(s + 1) == Tk::string_lit && r_.tokens[s + 1].has(tok_flag::continued)) ++s;
    if (kind(s + 1) == Tk::l_brace) {
      at(k).kind = ItemKind::linkage_block;
      at(k).end = nested(k, s + 1, scope);
      return k;
    }
  }
  u32 ns = kind(j) == Tk::kw_inline ? j + 1 : j;
  if (kind(ns) == Tk::kw_namespace) {
    // `namespace N = M;` is an alias: a declaration.
    u32 h = ns + 1;
    while (kind(h) == Tk::identifier || kind(h) == Tk::coloncolon || kind(h) == Tk::kw_inline ||
           (kind(h) == Tk::l_square && kind(h + 1) == Tk::l_square) || (kind(h) == Tk::l_paren && kind(h - 1) == Tk::identifier)) {
      h = kind(h) == Tk::l_square || kind(h) == Tk::l_paren ? match(h) : h + 1;  // `__attribute__((…))` too
    }
    if (kind(h) == Tk::l_brace) {
      at(k).kind = ItemKind::namespace_def;
      std::string inner = scope;
      for (u32 n = ns + 1; n < h; ++n) {
        if (kind(n) == Tk::l_square || (kind(n) == Tk::identifier && kind(n + 1) == Tk::l_paren)) {
          n = match(kind(n) == Tk::l_square ? n : n + 1) - 1;  // past attributes
          continue;
        }
        if (kind(n) != Tk::identifier) continue;
        if (!inner.empty()) inner += "::";
        inner += r_.name(r_.tokens[n]);
      }
      if (h == ns + 1) inner += scope.empty() ? "(anonymous)" : "::(anonymous)";
      at(k).end = nested(k, h, inner);
      return k;
    }
  }
  if (kind(j) == Tk::kw_consteval && kind(j + 1) == Tk::l_brace) {
    at(k).kind = ItemKind::consteval_block;
    at(k).body_begin = j + 1;
    at(k).body_end = at(k).end = i_ = match(j + 1);
    local_types(k, at(k).body_begin, at(k).body_end);
    return k;
  }
  if ((kind(j) == Tk::kw_public || kind(j) == Tk::kw_protected || kind(j) == Tk::kw_private) &&
      kind(j + 1) == Tk::colon) {
    // Keep a prefixed label separate from the following member for declaration diagnostics.
    bool prefixed_member = j != at(k).begin && parent != none && at(parent).kind == ItemKind::class_def;
    at(k).kind = prefixed_member ? ItemKind::declaration : ItemKind::access_spec;
    at(k).end = i_ = j + 2;
    return k;
  }
  if ((kind(j) == Tk::kw_template && kind(j + 1) != Tk::less) ||
      (kind(j) == Tk::kw_extern && kind(j + 1) == Tk::kw_template && kind(j + 2) != Tk::less))
    at(k).explicit_instantiation = true;
  // Template heads; `template<>` begins an explicit specialization, which is no template
  // ([temp.expl.spec]/1).
  while (kind(j) == Tk::kw_template && kind(j + 1) == Tk::less) {
    if (kind(j + 2) != Tk::greater) ++at(k).template_depth;
    else at(k).specialization = true;
    j = match_angle(j + 1);
  }
  i_ = j;
  general(k, unnamed_types);
  if (at(k).kind == ItemKind::function) {
    local_types(k, at(k).body_begin, at(k).body_end);
  } else if (at(k).kind == ItemKind::declaration) {
    local_types(k, at(k).begin, at(k).end);  // in a lambda of an initializer or default argument
  }
  return k;
}

// Block-scope type definitions are items of their own. A class's members are split by `nested`,
// so a local type in one of its member functions belongs to that function.
void Splitter::local_types(u32 k, u32 from, u32 to) {
  const u32 saved = i_;
  for (u32 j = from; j < to; ++j) {
    const bool enumeration = kind(j) == Tk::kw_enum && at(k).kind == ItemKind::function;
    if (!enumeration && !is_class_key(kind(j))) continue;
    // `enum class E`, a trailing return type `-> struct S {…}`, `new struct S{…}`: no class-head.
    u32 before = j;  // past cv-qualifiers: `-> const struct S {`
    while (before > from && (kind(before - 1) == Tk::kw_const || kind(before - 1) == Tk::kw_volatile)) --before;
    if (j > from && (kind(j - 1) == Tk::kw_enum || (before > from && (kind(before - 1) == Tk::arrow || kind(before - 1) == Tk::kw_new))))
      continue;
    // `enum class E` and `enum struct E`: the head goes on after the second key ([dcl.enum]).
    const bool scoped = enumeration && (kind(j + 1) == Tk::kw_class || kind(j + 1) == Tk::kw_struct);
    const u32 open = local_class_open(scoped ? j + 1 : j, to);
    if (open == none) continue;
    const u32 name = class_name_token(j, open);
    if (enumeration) {
      if (scoped && name == 0) continue;  // a scoped enumeration needs a name ([dcl.enum]/2)
      const u32 end = match(open, /*require_close=*/true);
      if (end == none || end > to || kind(end - 1) != Tk::r_brace) continue;
      const std::string scope = at(k).scope + (at(k).scope.empty() ? "" : "::") + "(local)";
      const u32 e = add(k, scope);
      at(e).kind = ItemKind::enum_def;
      at(e).begin = j;
      at(e).brace_begin = open;
      at(e).brace_end = at(e).end = end;
      at(e).local_owner = k;
      at(k).members.push_back(e);
      j = end - 1;
      continue;
    }
    const u32 after = match(open);
    const bool without_declarator = name == 0 && (kind(j) == Tk::kw_union
        ? anonymous_union_ends(after) : kind(after) == Tk::semi);
    if (without_declarator && kind(j) != Tk::kw_union) {
      j = after - 1;
      continue;
    }
    const std::string scope = at(k).scope + (at(k).scope.empty() ? "" : "::") + "(local)";
    const u32 c = add(k, scope);
    at(c).kind = ItemKind::class_def;
    at(c).begin = j;
    at(c).local_owner = k;
    const bool typedef_ = name == 0 && before == j && before > from && kind(before - 1) == Tk::kw_typedef;
    if (typedef_)
      at(c).typedef_linkage_name = typedef_linkage_name(past_gnu_attributes(after));
    at(c).anonymous_union_variable = without_declarator && !typedef_;
    const std::string inner = scope + "::" + (name != 0 ? class_scope(name, open) : std::string("(unnamed)"));
    at(c).end = nested(c, open, inner);
    at(k).members.push_back(c);
    j = at(c).end - 1;
  }
  i_ = saved;
}

u32 Splitter::nested(u32 k, u32 open, const std::string& scope) {
  i_ = open + 1;
  std::vector<u32> members;
  list(k, scope, members);
  at(k).members = std::move(members);
  if (kind(i_) == Tk::r_brace) ++i_;
  at(k).brace_begin = open;
  at(k).brace_end = i_;
  return i_;
}

// A ctor-initializer from the `:` at `j` to the end of the compound statement: the body's `{` is
// the first one that ends a mem-initializer list (after `)`, `}` or `...`).
u32 Splitter::ctor_initializer(u32 j) {
  for (++j; kind(j) != Tk::eof && kind(j) != Tk::semi; ++j) {
    Tk k = kind(j);
    if (k == Tk::l_paren || k == Tk::l_square) {
      j = match(j) - 1;
    } else if (k == Tk::l_brace) {
      Tk prev = kind(j - 1);
      if (prev == Tk::r_paren || prev == Tk::r_brace || prev == Tk::ellipsis) return j;
      j = match(j) - 1;
    }
  }
  return j;
}

bool simple_type_keyword(Tk t) {
  switch (t) {
  case Tk::kw_void: case Tk::kw_bool: case Tk::kw_char: case Tk::kw_char8_t: case Tk::kw_char16_t:
  case Tk::kw_char32_t: case Tk::kw_wchar_t: case Tk::kw_short: case Tk::kw_int: case Tk::kw_long:
  case Tk::kw_signed: case Tk::kw_unsigned: case Tk::kw_float: case Tk::kw_double: case Tk::kw_auto:
  case Tk::kw___int128: case Tk::kw__Float32: case Tk::kw__Float64:
    return true;
  default: return false;
  }
}

// Whether a token can begin a declaration but not continue the declarators after a class or
// enum body (`struct S { … } const s;` continues; `struct S { … } int main()` does not).
bool begins_declaration_only(Tk t) {
  if (simple_type_keyword(t)) return true;
  switch (t) {
  case Tk::kw_struct: case Tk::kw_class: case Tk::kw_union: case Tk::kw_enum: case Tk::kw_namespace:
  case Tk::kw_template: case Tk::kw_using: case Tk::kw_static_assert: case Tk::kw_export:
  case Tk::kw___extension__:
    return true;
  default: return false;
  }
}

// After a requires-clause's constraint-logical-or-expression ([temp.pre]): primaries joined by
// `&&` and `||`. A value type-trait built-in's parentheses belong to the primary.
static u32 after_requires_clause(u32 j, auto kind, auto match, auto match_angle, auto value_trait) {
  for (;;) {
    if (kind(j) == Tk::l_paren) {
      j = match(j);
    } else if (kind(j) == Tk::kw_requires) {
      ++j;
      if (kind(j) == Tk::l_paren) j = match(j);
      if (kind(j) == Tk::l_brace) j = match(j);
    } else if (kind(j) == Tk::kw_true || kind(j) == Tk::kw_false) {
      ++j;
    } else {
      // A possibly qualified name, perhaps a template-id: an identifier after it begins what
      // the clause constrains (`requires C<T> T f(T)`, `requires C<T> W(T) -> W<T>`).
      if (kind(j) == Tk::coloncolon) ++j;
      while (kind(j) == Tk::identifier) {
        ++j;
        if (kind(j) == Tk::less) j = match_angle(j);
        if (kind(j) != Tk::coloncolon) break;
        ++j;
      }
      if (kind(j) == Tk::l_paren && value_trait(j - 1)) j = match(j);
    }
    if (kind(j) != Tk::ampamp && kind(j) != Tk::pipepipe) return j;
    ++j;
  }
}

// Any other item: a declaration, or a definition of a function, class or enum.
void Splitter::general(u32 k, u32& unnamed_types) {
  u32 j = i_;
  if (at(k).template_depth && kind(j) == Tk::kw_requires)
    j = after_requires_clause(j + 1, [this](u32 n) { return kind(n); },
                              [this](u32 n) { return match(n); },
                              [this](u32 n) { return match_angle(n); },
                              [this](u32 n) { return is_value_trait(r_, n); });
  bool initializer = false;  // a depth-0 `=` was seen: braces are initializers
  bool params = false;       // a declarator's parameter list was seen
  bool trailing_requires = false;  // the declarator's trailing requires-clause began
  u32 class_key = none;      // the class-key or `enum` of a class-head, if any
  bool base_clause = false;  // a `:` after the class-key, before any parameter list
  bool typedef_ = false;
  // `?`s outside delimiters still waiting for their `:`: in a template argument of a declarator
  // (`-> S<T, C<T> ? 1 : 2>`), that `:` begins no ctor-initializer (#1781).
  u32 conditionals = 0;
  auto finish_body = [&](u32 body_begin, u32 end) {
    at(k).kind = ItemKind::function;
    at(k).body_begin = body_begin;
    at(k).body_end = at(k).end = i_ = end;
  };
  for (;;) {
    Tk t = kind(j);
    Tk prev = j > at(k).begin ? kind(j - 1) : Tk::eof;
    switch (t) {
    case Tk::eof:
    case Tk::r_brace:  // the enclosing list ends: the item is cut here
      at(k).end = i_ = j;
      return;
    case Tk::semi:
      at(k).end = i_ = j + 1;
      return;
    case Tk::l_paren: {
      // An integer-literal-led `auto(...)` is an expression, including inside a template-id.
      const bool decay_copy = prev == Tk::kw_auto && kind(j + 1) == Tk::int_lit;
      if (!initializer && prev != Tk::kw_decltype && prev != Tk::kw___typeof && prev != Tk::kw_noexcept && prev != Tk::kw_alignas &&
          prev != Tk::kw_sizeof && prev != Tk::kw_alignof && prev != Tk::kw_explicit && prev != Tk::kw_typeid &&
          prev != Tk::kw_static_assert && prev != Tk::kw_asm && prev != Tk::kw_requires && !decay_copy &&
          !(prev == Tk::kw_operator) &&
          // a GNU attribute or asm label, _BitInt(N), or a type-transforming built-in (docs/EXTENSIONS.md)
          !(j > at(k).begin && (is_name(j - 1, "__attribute__") || is_name(j - 1, "_BitInt") ||
                                transform_trait(j - 1)))) {
        params = true;
      }
      j = match(j);
      continue;
    }
    case Tk::l_square:
      j = match(j);
      continue;
    case Tk::less:
      // A template argument list in the decl-specifiers or the declarator (`Arr<get()> s{};`): a
      // call in it is no parameter list, so a following `{` is no function body (#1886). An
      // unclosed `<` is a comparison (a bit-field's width).
      if (!initializer && prev == Tk::identifier) {
        const u32 close = match_angle(j, /*require_close=*/true);
        j = close == none ? j + 1 : close;
        continue;
      }
      ++j;
      continue;
    case Tk::kw_operator:
      // `operator=`, `operator()`: the operator's tokens are no `=` and no parameter list.
      if (kind(j + 1) == Tk::l_paren && kind(j + 2) == Tk::r_paren) j += 3;
      else if (kind(j + 1) == Tk::l_square && kind(j + 2) == Tk::r_square) j += 3;
      else j += 2;
      continue;
    case Tk::equal:
      if (params && !initializer && (kind(j + 1) == Tk::kw_default || kind(j + 1) == Tk::kw_delete)) {
        u32 e = j + 1;
        while (kind(e) != Tk::semi && kind(e) != Tk::eof && kind(e) != Tk::r_brace) {
          e = kind(e) == Tk::l_paren ? match(e) : e + 1;
        }
        finish_body(j, kind(e) == Tk::semi ? e + 1 : e);
        return;
      }
      initializer = true;
      ++j;
      continue;
    case Tk::question:
      if (!initializer) ++conditionals;
      ++j;
      continue;
    case Tk::colon:
      if (conditionals) {
        --conditionals;
        ++j;
        continue;
      }
      if (class_key != none && !params) {
        base_clause = true;
      } else if (params && !initializer && class_key == none) {
        u32 open = ctor_initializer(j);
        finish_body(j, kind(open) == Tk::l_brace ? match(open) : open);
        return;
      }
      ++j;
      continue;
    case Tk::kw_try:
      if (params && !initializer) {
        u32 body = j;
        u32 open = kind(j + 1) == Tk::colon ? ctor_initializer(j + 1) : j + 1;
        u32 e = kind(open) == Tk::l_brace ? match(open) : open;
        while (kind(e) == Tk::kw_catch && kind(e + 1) == Tk::l_paren) {
          u32 handler = match(e + 1);
          e = kind(handler) == Tk::l_brace ? match(handler) : handler;
        }
        finish_body(body, e);
        return;
      }
      ++j;
      continue;
    case Tk::kw_requires: {
      // After a parameter list and before a trailing requires-clause, a `&&` ends a ref-qualifier
      // (`f() && requires C<T>`) or a trailing return type: this `requires` begins the
      // requires-clause ([dcl.decl.general]), whose `(…)` and the body that follows are no
      // requires-expression's.
      const bool declarator_clause = params && !initializer && !trailing_requires;
      if (declarator_clause) trailing_requires = true;
      // A requires-expression, after an operator or another `requires`: its parameter list and
      // its requirement braces are no declarator and no body.
      if (!(declarator_clause && prev == Tk::ampamp) &&
          (prev == Tk::kw_requires || prev == Tk::ampamp || prev == Tk::pipepipe || prev == Tk::exclaim ||
           prev == Tk::l_paren || prev == Tk::equal || prev == Tk::comma)) {
        ++j;
        if (kind(j) == Tk::l_paren) j = match(j);
        if (kind(j) == Tk::l_brace) j = match(j);
        continue;
      }
      ++j;
      continue;
    }
    case Tk::kw_class:
    case Tk::kw_struct:
    case Tk::kw_union:
    case Tk::kw_enum:
      if (class_key == none && !initializer && !params) {
        class_key = j;
        // In a directly named explicit class specialization ([temp.expl.spec]), a balanced
        // template-id keeps its argument groups inside the head.
        if (j == i_ && t != Tk::kw_enum && at(k).specialization && at(k).template_depth == 0 &&
            kind(j + 1) == Tk::identifier && kind(j + 2) == Tk::less) {
          u32 end = match_angle(j + 2, /*require_close=*/true);
          if (end != none && (kind(end) == Tk::l_brace || kind(end) == Tk::colon || kind(end) == Tk::semi)) {
            j = end;
            continue;
          }
        }
      }
      ++j;
      continue;
    case Tk::kw_typedef:
      typedef_ = true;
      ++j;
      continue;
    case Tk::l_brace: {
      // A direct braced auto argument can appear in a trailing return type or a base clause.
      const bool braced_auto_argument = prev == Tk::kw_auto && j >= at(k).begin + 2 &&
                                        (kind(j - 2) == Tk::less || kind(j - 2) == Tk::comma);
      if (initializer || braced_auto_argument) {
        j = match(j);
        continue;
      }
      if (base_clause && kind(class_key) != Tk::kw_enum) {
        if (const u32 end = braced_base_argument_end(j); end != none) {
          j = end;
          continue;
        }
      }
      if (class_key != none && (base_clause || (!params && is_class_head(class_key, j)))) {
        // A class or enum body; declarators may follow it.
        bool is_enum = kind(class_key) == Tk::kw_enum;
        u32 name = class_name_token(class_key, j);
        u32 alias = none;
        if (name == 0 && typedef_) {
          const u32 after = past_gnu_attributes(match(j));
          if (!is_enum) alias = typedef_linkage_name(after);
          else if (kind(after) == Tk::identifier) alias = after;
        }
        bool named_by_typedef = alias != none;
        u32 parent = at(k).parent;
        if (name == 0 && !named_by_typedef &&
            ((!is_enum && typedef_) || (parent != none && at(parent).kind == ItemKind::class_def)))
          at(k).unnamed_type_ordinal = unnamed_types++;
        at(k).typedef_linkage_name = alias;
        at(k).kind = is_enum ? ItemKind::enum_def : ItemKind::class_def;
        if (is_enum) {
          at(k).brace_begin = j;
          j = at(k).brace_end = match(j);
        } else {
          std::string inner = at(k).scope;
          if (!inner.empty()) inner += "::";
          if (name != 0) inner += class_scope(name, j);
          else if (named_by_typedef) inner += r_.name(r_.tokens[alias]);
          else if (at(k).unnamed_type_ordinal != none) inner += std::format("(unnamed type {})", at(k).unnamed_type_ordinal);
          else inner += "(anonymous)";
          j = nested(k, j, inner);
          at(k).anonymous_union_variable = kind(class_key) == Tk::kw_union && name == 0 && !typedef_ &&
              at(k).unnamed_type_ordinal == none && anonymous_union_ends(j);
        }
        // A `;` missing after the body ([class.pre], [dcl.enum]): what follows can only begin a
        // new declaration, so the item ends at the brace and its analysis reports the `;`.
        if (begins_declaration_only(kind(j))) {
          at(k).end = i_ = j;
          return;
        }
        class_key = none;
        base_clause = false;
        params = false;
        trailing_requires = false;
        continue;
      }
      if (params) {
        finish_body(j, match(j));
        return;
      }
      j = match(j);  // a brace initializer, `int x{1}`
      continue;
    }
    default:
      ++j;
      continue;
    }
  }
}

}  // namespace ycxx::items

namespace ycxx::items {

// The skeleton's declared names (ast.md §3.1), from the tokens of an item whose boundaries are
// known. Lookup-free: at namespace and class scope every item is a declaration, so its
// declarator-ids can be found from tokens, constructors included ([class.ctor.general]).
class Names {
public:
  Names(const pp::Region& r, Items& out) : r_(r), out_(out) {}

  void run(u32 k) {
    Item& it = out_.items[k];
    switch (it.kind) {
    case ItemKind::namespace_def: namespace_names(k); break;
    case ItemKind::class_def:
    case ItemKind::enum_def: class_names(k); break;
    case ItemKind::declaration:
    case ItemKind::function: declaration_names(k, start_of(k), it.has_body() ? it.body_begin : it.end); break;
    default: break;
    }
    for (u32 m : out_.items[k].members) run(m);
    if (it.anonymous_union_variable && it.local_owner == none) anonymous_union_names(k);
  }

private:
  void anonymous_union_names(u32 k) {
    const Item& item = out_.items[k];
    // The unnamed type is ordinal zero. The unnamed storage object defines no lookup name.
    add(k, {}, item.brace_begin, name_flag::definition);
    for (u32 m : item.members) {
      const Item& member = out_.items[m];
      for (const DeclName& name : member.names) {
        constexpr auto other = name_flag::type | name_flag::namespace_ | name_flag::friend_ | name_flag::unknown;
        if (name.name.empty() || (name.flags & other)) continue;
        add(k, name.name, member.begin + name.offset, 0);
        out_.items[k].names.back().anonymous_union_candidate = true;
      }
    }
  }

  Tk kind(u32 j) const { return j < r_.tokens.size() ? r_.tokens[j].kind : Tk::eof; }
  std::string_view name(u32 j) const { return r_.name(r_.tokens[j]); }
  bool is_name(u32 j, std::string_view s) const { return kind(j) == Tk::identifier && name(j) == s; }
  bool transform_trait(u32 j) const { return is_transform_trait(r_, j); }
  u32 match(u32 j) const {
    int depth = 0;
    for (; kind(j) != Tk::eof; ++j) {
      Tk k = kind(j);
      if (k == Tk::l_paren || k == Tk::l_square || k == Tk::l_brace) ++depth;
      else if (k == Tk::r_paren || k == Tk::r_square || k == Tk::r_brace) {
        if (--depth <= 0) return j + 1;
      }
    }
    return j;
  }
  u32 match_angle(u32 j, u32 limit) const {
    int depth = 0;
    for (; j < limit; ++j) {
      Tk k = kind(j);
      if (k == Tk::l_paren || k == Tk::l_square || k == Tk::l_brace) j = match(j) - 1;
      else if (k == Tk::less) ++depth;
      else if (k == Tk::greater || k == Tk::greatergreater) {
        depth -= k == Tk::greater ? 1 : 2;
        if (depth <= 0) return j + 1;
      } else if (k == Tk::semi) {
        return j;
      }
    }
    return j;
  }

  void add(u32 k, std::string n, u32 at, u8 flags) {
    Item& it = out_.items[k];
    if (it.template_depth > 0 && (flags & name_flag::enumerator) == 0) flags |= name_flag::template_;
    // `template<…> class-key X<args>`, `template<…> T v<args>`: a partial specialization's name.
    // An explicit instantiation's names are no declarations lookup finds either.
    if (it.specialization || it.explicit_instantiation ||
        (it.template_depth > 0 && kind(at + 1) == Tk::less && !n.starts_with("operator")))
      flags |= name_flag::specialization;
    it.names.push_back({std::move(n), at - it.begin, static_cast<u32>(it.names.size()), flags});
  }

  // A GNU attribute or asm label, `__attribute__((…))` or `__asm(…)`, which no name is in
  // (docs/EXTENSIONS.md).
  bool gnu_extension(u32 n) const {
    return kind(n + 1) == Tk::l_paren &&
           (kind(n) == Tk::kw_asm || is_name(n, "__attribute__"));
  }

  // The first token after the declaration marker, attributes, linkage and template-heads.
  u32 start_of(u32 k) const {
    const Item& it = out_.items[k];
    u32 j = it.declaration_begin();
    for (;;) {
      Tk t = kind(j);
      if (t == Tk::l_square && kind(j + 1) == Tk::l_square) j = match(j);
      else if ((t == Tk::kw_alignas && kind(j + 1) == Tk::l_paren) || gnu_extension(j)) j = match(j + 1);
      else if (t == Tk::kw_export) ++j;
      else if (t == Tk::kw_template && kind(j + 1) == Tk::less) j = match_angle(j + 1, it.end);
      else if (t == Tk::kw_extern && kind(j + 1) == Tk::string_lit) j += 2;
      else if (t == Tk::kw_requires)
        j = after_requires_clause(j + 1, [this](u32 n) { return kind(n); },
                                  [this](u32 n) { return match(n); },
                                  [this, &it](u32 n) { return match_angle(n, it.end); },
                                  [this](u32 n) { return is_value_trait(r_, n); });
      else break;
    }
    return j;
  }

  // `namespace a::b::c` (C++17, [namespace.def]) declares each component in the one before it, the
  // first in the enclosing namespace.
  void namespace_names(u32 k) {
    Item& it = out_.items[k];
    for (u32 n = it.declaration_begin(); n < it.brace_begin; ++n) {
      // Past attributes: `[[…]]`, and GNU `__attribute__((…))` (docs/EXTENSIONS.md).
      if (kind(n) == Tk::l_square || (kind(n) == Tk::identifier && kind(n + 1) == Tk::l_paren)) {
        n = match(kind(n) == Tk::l_square ? n : n + 1) - 1;  // the loop steps past the closer
        continue;
      }
      if (kind(n) == Tk::identifier) add(k, std::string(name(n)), n, name_flag::namespace_ | name_flag::definition);
    }
  }

  void class_names(u32 k) {
    Item& it = out_.items[k];
    u32 s = start_of(k);
    bool friend_ = false;
    bool typedef_ = false;  // `typedef struct { … } T;`: the declarators are typedef-names
    u32 key = s;
    while (key < it.brace_begin && kind(key) != Tk::kw_class && kind(key) != Tk::kw_struct &&
           kind(key) != Tk::kw_union && kind(key) != Tk::kw_enum) {
      friend_ = friend_ || kind(key) == Tk::kw_friend;
      typedef_ = typedef_ || kind(key) == Tk::kw_typedef;
      ++key;
    }
    bool is_enum = kind(key) == Tk::kw_enum;
    bool scoped = is_enum && (kind(key + 1) == Tk::kw_class || kind(key + 1) == Tk::kw_struct);
    u32 head = none;
    u32 qual = none;
    int angle = 0;
    for (u32 n = key + 1; n < it.brace_begin; ++n) {
      Tk t = kind(n);
      if (t == Tk::l_square || t == Tk::l_paren || t == Tk::l_brace) n = match(n) - 1;
      else if (gnu_extension(n)) n = match(n + 1) - 1;
      else if (t == Tk::less) ++angle;
      else if (t == Tk::greater || t == Tk::greatergreater) {
        angle -= t == Tk::greater ? 1 : 2;
        if (angle == 0 && kind(n + 1) == Tk::coloncolon && head != none) {
          if (qual == none) qual = head;
          head = none;
        }
      } else if (t == Tk::colon && angle <= 0) break;
      else if (t == Tk::identifier && angle <= 0) {
        if (kind(n + 1) == Tk::coloncolon) {
          if (qual == none) qual = n;
        } else if (is_enum || head == none || !is_name(n, "final")) {
          head = n;
        }
      }
    }
    u32 after_attributes = it.brace_end;
    while (is_name(after_attributes, "__attribute__") && kind(after_attributes + 1) == Tk::l_paren)
      after_attributes = match(after_attributes + 1);
    // The first ordinal represents the unnamed class itself. Its typedef-name is visible
    // only at its own declarator, even when it supplies the class's linkage name.
    if (head == none && is_enum && it.typedef_linkage_name != none) head = it.typedef_linkage_name;
    if (head != none) {
      if (qual != none) {
        it.qualifier_begin = qual;
        it.qualifier_end = head;
      }
      add(k, std::string(name(head)), head,
          name_flag::type | name_flag::definition | (friend_ ? name_flag::friend_ : 0));
    } else if (is_enum || it.unnamed_type_ordinal != none || it.typedef_linkage_name != none ||
               it.anonymous_union_variable) {
      // The type has the first declaration ordinal even when it binds no name.
      add(k, {}, key, name_flag::type | name_flag::definition);
    }
    if (is_enum) {
      // Enumerators: the identifier at the start of each comma-separated entry.
      bool entry = true;
      for (u32 n = it.brace_begin + 1; n + 1 < it.brace_end; ++n) {
        Tk t = kind(n);
        if (t == Tk::l_paren || t == Tk::l_square || t == Tk::l_brace) {
          n = match(n) - 1;
          entry = false;
        } else if (t == Tk::comma) {
          entry = true;
        } else if (entry && t == Tk::identifier) {
          add(k, std::string(name(n)), n, name_flag::definition | (scoped ? 0 : name_flag::enumerator));
          entry = false;
        } else {
          entry = entry && t == Tk::l_square;  // attributes before an enumerator
        }
      }
    }
    // Declarators after the body: `struct S { … } s, *p;`.
    if (!it.anonymous_union_variable && kind(after_attributes) != Tk::semi && after_attributes < it.end) {
      declarators(k, after_attributes, it.end, Flags{.type = typedef_, .definition = !typedef_});
    }
  }

  struct Flags {
    bool type = false;
    bool friend_ = false;
    bool definition = false;
    bool unknown = false;
  };

  // A declaration's names: aliases, using-declarations, typedefs, forward class declarations,
  // concepts, and declarators.
  void declaration_names(u32 k, u32 s, u32 limit) {
    Item& it = out_.items[k];
    if (limit > it.begin && kind(limit - 1) == Tk::semi && !it.has_body()) --limit;
    if (s >= limit) return;
    Tk t = kind(s);
    if (t == Tk::kw_static_assert || t == Tk::kw_asm) return;
    if (t == Tk::kw_using) {
      if (kind(s + 1) == Tk::kw_namespace || kind(s + 1) == Tk::kw_enum) return;
      u32 n = s + 1;
      if (kind(n) == Tk::identifier) {
        u32 a = n + 1;
        while (kind(a) == Tk::l_square && kind(a + 1) == Tk::l_square) a = match(a);
        if (kind(a) == Tk::equal) {
          add(k, std::string(name(n)), n, name_flag::type);
          return;
        }
      }
      // A using-declaration: the last name of each declarator.
      u32 last = none;
      std::string spelled;
      for (u32 j = s + 1; j <= limit; ++j) {
        if (j == limit || kind(j) == Tk::comma) {
          if (last != none) add(k, std::move(spelled), last, name_flag::unknown);
          last = none;
        } else if (kind(j) == Tk::identifier) {
          last = j;
          spelled = name(j);
        } else if (kind(j) == Tk::kw_operator) {
          last = j;
          if (auto id = literal_operator_id(r_, j, limit)) {
            spelled = lex::literal_operator_name(id->suffix);
            j = id->end - 1;
          } else {
            // An operator-function-id or conversion-function-id ([class.conv.fct]).
            spelled = "operator";
            j = operator_spelling(j + 1, limit, spelled, /*comma_ends=*/true) - 1;
          }
        } else if (kind(j) == Tk::less) {
          j = match_angle(j, limit) - 1;
        }
      }
      return;
    }
    if (t == Tk::kw_concept) {
      if (kind(s + 1) == Tk::identifier) add(k, std::string(name(s + 1)), s + 1, name_flag::definition);
      return;
    }
    Flags f;
    bool is_extern = false;
    bool is_static = false;
    bool is_inline = false;
    bool has_init = false;
    // Decl-specifiers that change what the names are.
    for (u32 j = s; j < limit; ++j) {
      Tk d = kind(j);
      if (d == Tk::l_paren || d == Tk::l_square || d == Tk::l_brace) {
        if (d == Tk::l_brace) has_init = true;
        j = match(j) - 1;
      } else if (d == Tk::equal) {
        has_init = true;
        break;
      }
      f.type = f.type || d == Tk::kw_typedef;
      f.friend_ = f.friend_ || d == Tk::kw_friend;
      is_extern = is_extern || d == Tk::kw_extern;
      is_static = is_static || d == Tk::kw_static;
      is_inline = is_inline || d == Tk::kw_inline || d == Tk::kw_constexpr;
    }
    // Standalone class declarations and opaque-enum-declarations declare a type name.
    u32 key = s;
    while (key < limit && (kind(key) == Tk::kw_friend || kind(key) == Tk::kw_extern)) ++key;
    if (is_class_key(kind(key)) || kind(key) == Tk::kw_enum) {
      u32 n = key + 1;
      if (kind(key) == Tk::kw_enum) {
        if (kind(n) == Tk::kw_class || kind(n) == Tk::kw_struct) ++n;
      }
      while ((kind(n) == Tk::l_square && kind(n + 1) == Tk::l_square) ||
             ((is_name(n, "__attribute__") || (is_class_key(kind(key)) && kind(n) == Tk::kw_alignas)) &&
              kind(n + 1) == Tk::l_paren))
        n = match(kind(n) == Tk::l_square ? n : n + 1);
      u32 head = none;
      for (; n < limit && (kind(n) == Tk::identifier || kind(n) == Tk::coloncolon); ++n) {
        if (kind(n) == Tk::identifier) head = n;
      }
      // `class-key X<args>` heads a specialization's declaration or definition, or names a class
      // in a declaration (`struct X<int>* p;`, [dcl.type.elab]) whose declarators follow (#2096).
      const auto specialization_head = [&] {
        const u32 e = match_angle(n, limit);
        return e >= limit || kind(e) == Tk::colon || kind(e) == Tk::l_brace ||
               (is_name(e, "final") && (e + 1 >= limit || kind(e + 1) == Tk::colon || kind(e + 1) == Tk::l_brace));
      };
      if (head != none && (n == limit || kind(n) == Tk::colon || (kind(n) == Tk::less && specialization_head()))) {
        add(k, std::string(name(head)), head, name_flag::type | (f.friend_ ? name_flag::friend_ : 0));
        return;
      }
    }
    bool in_class = it.parent != none && out_.items[it.parent].kind == ItemKind::class_def;
    f.definition = it.has_body() || !(f.type || (is_extern && !has_init) || (in_class && is_static && !is_inline));
    declarators(k, s, limit, f);
    // Keep the possible introduction after the declarator ordinals.
    if (in_class && !f.friend_ && !it.names.empty() && !it.template_depth) {
      for (u32 j = s; j + 2 < limit; ++j) {
        Tk d = kind(j);
        if (is_class_key(d) && kind(j + 1) == Tk::identifier &&
            kind(j + 2) != Tk::coloncolon && kind(j + 2) != Tk::less) {
          add(k, std::string(name(j + 1)), j + 1, name_flag::type);
          it.names.back().member_elaborated_candidate = true;
          break;
        }
        if (d != Tk::kw_const && d != Tk::kw_volatile && d != Tk::kw_typedef &&
            d != Tk::kw_static && d != Tk::kw_inline && d != Tk::kw_extern &&
            d != Tk::kw_constexpr && d != Tk::kw_mutable && d != Tk::kw_virtual)
          break;
      }
    }
  }

  // The declarator-ids of the init-declarators in [s, limit): split at depth-0 commas; template
  // arguments count as brackets outside initializers.
  void declarators(u32 k, u32 s, u32 limit, Flags f) {
    u32 begin = s;
    bool init = false;
    bool first = true;
    for (u32 j = s; j <= limit; ++j) {
      Tk t = j < limit ? kind(j) : Tk::semi;
      if (j == limit || (t == Tk::comma)) {
        declarator(k, begin, j, f, first);
        first = false;
        begin = j + 1;
        init = false;
      } else if (t == Tk::l_paren || t == Tk::l_square || t == Tk::l_brace) {
        j = std::min(match(j), limit) - 1;
      } else if (t == Tk::equal) {
        init = true;
      } else if (t == Tk::less && !init && j > s && (kind(j - 1) == Tk::identifier || kind(j - 1) == Tk::greater)) {
        j = match_angle(j, limit) - 1;
      } else if (t == Tk::kw_operator) {
        ++j;  // `operator,` and `operator<` are no separators
      }
    }
  }

  // The rest of an operator-function-id or conversion-function-id after `operator`, from `n`,
  // appended to `spelled` as declarators spell it; the first token after it: a `(`, `to`, or
  // with `comma_ends` a `,` past its first token (a using-declarator's end).
  u32 operator_spelling(u32 n, u32 to, std::string& spelled, bool comma_ends) {
    const u32 first = n;
    if ((kind(n) == Tk::l_paren && kind(n + 1) == Tk::r_paren) ||
        (kind(n) == Tk::l_square && kind(n + 1) == Tk::r_square)) {
      spelled += kind(n) == Tk::l_paren ? "()" : "[]";
      n += 2;
    }
    for (; n < to && kind(n) != Tk::l_paren && !(comma_ends && n > first && kind(n) == Tk::comma); ++n) {
      Tk o = kind(n);
      bool word = o == Tk::identifier || lex::is_keyword(o) || lex::is_literal(o);
      if (word && spelled.back() != 'r' && spelled != "operator") spelled += ' ';
      if (word && spelled == "operator" && o != Tk::string_lit) spelled += ' ';
      spelled += r_.spelling(r_.tokens[n]);
    }
    return n;
  }

  void declarator(u32 k, u32 from, u32 to, Flags f, bool first) {
    u32 cand = none;
    u32 cand_end = none;
    std::string spelled;
    u32 qual = none;
    u32 qual_begin = none;
    u32 qual_end = none;
    bool function = false;
    bool has_type = !first;  // later declarators share the first one's decl-specifiers
    bool typed_name = false;  // a type was spelled before the candidate name
    u32 n = from;
    while (n < to) {
      Tk t = kind(n);
      if (t == Tk::l_square && kind(n + 1) == Tk::l_square) {
        n = match(n);
      } else if (((t == Tk::kw_decltype || t == Tk::kw___typeof || t == Tk::kw_alignas || t == Tk::kw_noexcept ||
                   t == Tk::kw_explicit || t == Tk::kw_sizeof) &&
                  kind(n + 1) == Tk::l_paren) ||
                 gnu_extension(n) ||
                 ((transform_trait(n) || is_name(n, "_BitInt")) && kind(n + 1) == Tk::l_paren)) {
        has_type = has_type || t == Tk::kw_decltype || t == Tk::kw___typeof || transform_trait(n) ||
                   is_name(n, "_BitInt");
        n = match(n + 1);
      } else if (t == Tk::identifier && kind(n + 1) == Tk::ellipsis && kind(n + 2) == Tk::l_square) {
        // A pack-index-specifier `T...[I]` ([dcl.type.pack.index]) spells a type, not a name.
        has_type = true;
        n = match(n + 2);
      } else if (t == Tk::identifier || t == Tk::coloncolon) {
        if (t == Tk::coloncolon || kind(n + 1) == Tk::coloncolon || (kind(n + 1) == Tk::less && angle_then_scope(n + 1, to))) {
          if (qual == none) qual = n;
          n = kind(n + 1) == Tk::less ? match_angle(n + 1, to) : n + 1;
          continue;
        }
        cand = n;
        spelled = name(n);
        typed_name = has_type;
        qual_begin = qual;
        qual_end = n;
        qual = none;
        n = kind(n + 1) == Tk::less ? match_angle(n + 1, to) : n + 1;
        // An earlier type spelling distinguishes `T f [[attr]] (int)` from `T [[attr]] (f)`.
        if (has_type) {
          while (n < to) {
            if (kind(n) == Tk::l_square && kind(n + 1) == Tk::l_square) n = match(n);
            else if (is_name(n, "__attribute__") && kind(n + 1) == Tk::l_paren) n = match(n + 1);
            else break;
          }
        }
        cand_end = n;
        has_type = true;
      } else if (t == Tk::tilde && kind(n + 1) == Tk::identifier) {
        cand = n;
        spelled = "~" + std::string(name(n + 1));
        qual_begin = qual;
        qual_end = n;
        qual = none;
        n += 2;
        cand_end = n;
      } else if (t == Tk::kw_operator) {
        cand = n;
        spelled = "operator";
        qual_begin = qual;
        qual_end = n;
        qual = none;
        if (auto id = literal_operator_id(r_, n, to)) {
          spelled = lex::literal_operator_name(id->suffix);
          n = cand_end = id->end;
          continue;
        }
        n = operator_spelling(n + 1, to, spelled, /*comma_ends=*/false);
        cand_end = n;
      } else if (t == Tk::l_paren) {
        // A ptr-operator after `(` starts a grouped declarator, including `T (C::*p)(…)`, unless
        // the `(` follows a declarator-id after a type: `S s(&i)` initializes `s`.
        bool ptr = kind(n + 1) == Tk::star || kind(n + 1) == Tk::amp || kind(n + 1) == Tk::ampamp || member_ptr_ahead(n + 1, to);
        // A member declaration declares no other class's constructor, so in `N::S(x);` the
        // qualified name is the type and the parentheses group the declarator (#1722); a
        // friend can name another class's constructor.
        const u32 parent = out_.items[k].parent;
        if (cand != none && n == cand_end && !typed_name && qual_begin != none && !f.friend_ && parent != none &&
            out_.items[parent].kind == ItemKind::class_def) {
          cand = none;
          qual_begin = none;
          spelled.clear();
          has_type = true;
        }
        const u32 close = match(n);
        const bool array_after = kind(close) == Tk::l_square && kind(close + 1) != Tk::l_square;
        const bool grouped_after_type =
            cand != none && n == cand_end && !typed_name && !ptr &&
            kind(cand) != Tk::tilde && kind(cand) != Tk::kw_operator &&
            (f.type || kind(close) == Tk::l_paren || array_after);
        if (cand != none && n == cand_end && (!ptr || typed_name) && !grouped_after_type) {
          function = true;
          break;
        }
        // A grouping parenthesis: `(*fp)(int)`, `T (fn)(int)`, `T (arr)[N]`, or `typedef T (fn)(int)`.
        Flags inner_f = f;
        if (!ptr && kind(close) == Tk::l_paren) inner_f.definition = f.definition && out_.items[k].has_body();
        u32 before = static_cast<u32>(out_.items[k].names.size());
        declarator(k, n + 1, close - 1, inner_f, first);
        if (out_.items[k].names.size() > before) return;
        n = close;
      } else if (t == Tk::l_square || t == Tk::equal || t == Tk::l_brace || t == Tk::colon || t == Tk::semi) {
        break;
      } else {
        has_type = has_type || simple_type_keyword(t);
        // The qualifier belongs to `C::*`, not to the name this declarator introduces.
        if (t == Tk::star && n > from && kind(n - 1) == Tk::coloncolon) qual = none;
        if (t == Tk::less) {
          n = match_angle(n, to);
          continue;
        }
        ++n;
      }
    }
    if (cand == none) return;
    // `explicit(opt) template-name ( parameters ) -> simple-template-id ;`: a deduction-guide
    // ([temp.deduct.guide]), whose name no lookup finds; no type precedes the template-name.
    if (first && function && !typed_name && qual_begin == none && cand_end == cand + 1 && !out_.items[k].has_body() &&
        kind(match(cand_end)) == Tk::arrow &&
        (kind(match(cand_end) + 1) == Tk::identifier || kind(match(cand_end) + 1) == Tk::coloncolon)) {
      out_.items[k].deduction_guide = spelled;
      return;
    }
    if (first && qual_begin != none) {
      out_.items[k].qualifier_begin = qual_begin;
      out_.items[k].qualifier_end = qual_end;
    }
    u8 flags = (f.type ? name_flag::type : 0) | (f.friend_ ? name_flag::friend_ : 0) |
               (f.unknown ? name_flag::unknown : 0);
    if (f.definition && !(function && !out_.items[k].has_body())) flags |= name_flag::definition;
    add(k, std::move(spelled), cand, flags);
  }

  // Whether the template arguments at `j` are followed by `::`: a qualifier `A<T>::`.
  bool angle_then_scope(u32 j, u32 to) const { return kind(match_angle(j, to)) == Tk::coloncolon; }

  bool member_ptr_ahead(u32 j, u32 to) const {
    u32 start = j;
    if (kind(j) == Tk::kw_decltype && kind(j + 1) == Tk::l_paren) {
      j = match(j + 1);
      if (kind(j) != Tk::coloncolon) return false;
      ++j;
    } else if (kind(j) == Tk::coloncolon) {
      ++j;
    }
    while (j < to && (kind(j) == Tk::identifier || kind(j) == Tk::kw_template)) {
      if (kind(j) == Tk::kw_template) ++j;
      if (kind(j) != Tk::identifier) break;
      u32 after = kind(j + 1) == Tk::less ? match_angle(j + 1, to) : j + 1;
      if (kind(after) != Tk::coloncolon) break;
      j = after + 1;
    }
    return j != start && kind(j) == Tk::star;
  }

  const pp::Region& r_;
  Items& out_;
};

// The tokens of an item's declaration part: everything but its body, the bodies of the members
// of a class, and the members of a namespace, linkage or export block.
template <class F>
void decl_tokens(const Items& items, u32 k, F&& f) {
  const Item& it = items.items[k];
  std::vector<std::pair<u32, u32>> skip;
  if (it.has_body()) skip.push_back({it.body_begin, it.body_end});
  if (it.kind == ItemKind::namespace_def || it.kind == ItemKind::linkage_block || it.kind == ItemKind::export_block) {
    skip.push_back({it.brace_begin + 1, it.brace_end});
  } else if (it.kind == ItemKind::class_def) {
    std::vector<u32> stack(it.members.begin(), it.members.end());
    while (!stack.empty()) {
      const Item& m = items.items[stack.back()];
      stack.pop_back();
      if (m.has_body()) skip.push_back({m.body_begin, m.body_end});
      stack.insert(stack.end(), m.members.begin(), m.members.end());
    }
  }
  std::ranges::sort(skip);
  std::size_t s = 0;
  for (u32 j = it.begin; j < it.end; ++j) {
    while (s < skip.size() && skip[s].second <= j) ++s;
    if (s < skip.size() && skip[s].first <= j) {
      j = skip[s].second - 1;
      continue;
    }
    f(j);
  }
}

constexpr Fp128 item_seed = fingerprint128(std::string_view("ycxx.items.ItemId"));
constexpr Fp128 body_seed = fingerprint128(std::string_view("ycxx.items.BodyId"));

}  // namespace ycxx::items

export namespace ycxx::items {

void hash_token(Hasher& h, const pp::Region& r, Tok t) {
  h.uint(static_cast<std::uint8_t>(t.kind));
  h.uint(static_cast<std::uint8_t>(t.flags & (tok_flag::continued | tok_flag::directive)));
  if (t.kind == Tk::identifier || lex::is_literal(t.kind)) {
    std::string_view s = r.spelling(t);
    h.uint(static_cast<std::uint64_t>(s.size()));
    h.bytes(s);
  } else if (t.kind == Tk::omp_directive) {
    const auto& directive = r.openmp_directives[t.payload];
    h.uint(std::to_underlying(directive.atomic_default)).uint(std::to_underlying(directive.requirement_issue));
    h.uint(directive.tokens.size());
    for (const pp::OpenMpToken& token : directive.tokens)
      h.uint(std::to_underlying(token.kind)).uint(token.spelling.size()).bytes(token.spelling);
  }
}

Items split(const pp::Region& r, Fp128 file) {
  Items out;
  Splitter(r, out).top();
  Names names(r, out);
  for (u32 k : out.top) names.run(k);
  // Ids: siblings in order, so an ordinal counts the earlier ones with the same hash. The items
  // inside a function body or declaration (local classes, their members) also hash that
  // owner's id, since their scope paths name no function (docs/design/local-classes.md).
  auto ids = [&](this auto& self, const std::vector<u32>& list, Fp128 owner) -> void {
    std::map<std::pair<std::uint64_t, std::uint64_t>, u32> seen;
    for (u32 k : list) {
      Hasher h;
      h.fp(item_seed).fp(file);
      if (owner != Fp128{}) h.fp(owner);
      h.uint(static_cast<std::uint64_t>(out.items[k].scope.size())).bytes(out.items[k].scope);
      if (out.items[k].unnamed_type_ordinal != none) h.uint(out.items[k].unnamed_type_ordinal);
      decl_tokens(out, k, [&](u32 j) { hash_token(h, r, r.tokens[j]); });
      Fp128 base = h.finish();
      Item& it = out.items[k];
      it.ordinal = seen[{base.lo, base.hi}]++;
      it.id = Hasher().fp(base).uint(it.ordinal).finish();
      if (it.has_body()) {
        Hasher b;
        b.fp(body_seed);
        for (u32 j = it.body_begin; j < it.body_end; ++j) hash_token(b, r, r.tokens[j]);
        it.body = b.finish();
      }
      const bool owns_locals = it.kind == ItemKind::function || it.kind == ItemKind::declaration ||
                               it.kind == ItemKind::consteval_block || it.local_owner != none || owner != Fp128{};
      self(it.members, owns_locals ? it.id : Fp128{});
    }
  };
  ids(out.top, Fp128{});
  return out;
}

engine::query_task<Items> RegionItems::run(engine::Ctx& cx, pp::FileId file) {
  const pp::Region& r = co_await cx.fetch<pp::Pp>(file);
  co_return split(r, fingerprint(file));
}

}  // namespace ycxx::items
