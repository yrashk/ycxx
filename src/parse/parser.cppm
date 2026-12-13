// The parser: recursive descent over one part of one item (docs/design/ast.md §3.2, §3.4), with
// a function per grammar production of [gram], calling sema's actions as it goes. It reads the
// region's tokens in [begin, end) and never past them, so a part is analysed alone, as the
// per-item queries require.
//
// The α subset (#39) is parsed; what lies beyond it is diagnosed as not supported where the
// grammar meets it, so M2 widens these functions rather than replacing them.
export module ycxx.parse:parser;

import std;
import ycxx.stack;
import ycxx.ast;
import ycxx.engine;
import ycxx.items;
import ycxx.pp;
import ycxx.sema;

export namespace ycxx::parse {

// Thrown when the input nests deeper than half of the thread's stack allows (#187), after the
// diagnostic; caught where an item's or a body's analysis begins, which then fails.
struct TooDeep {};

using lex::Tk;
using lex::Tok;
using sema::Builtin;
using sema::Diag;
using sema::Ex;
using sema::LangLinkage;
using sema::QualType;
using sema::u16;
using sema::u32;
using sema::u64;
using sema::u8;
using ast::ConstId;
using ast::EntityId;
using ast::NameId;
using ast::NodeId;

struct DeclAttributes {
  ast::GnuVisibility visibility = ast::GnuVisibility::none;
  bool weak = false;
  bool used = false;
  bool maybe_unused = false;
  std::optional<u32> constructor_priority{};  // 65535 for bare constructor
  std::optional<u32> init_priority{};
  bool bad_init_priority = false;
  std::string export_name{};
  std::string import_module{};
  std::string import_name{};

  void merge(const DeclAttributes& later) {
    visibility = std::max(visibility, later.visibility);
    weak |= later.weak;
    used |= later.used;
    maybe_unused |= later.maybe_unused;
    if (later.constructor_priority &&
        (!constructor_priority || *later.constructor_priority != 65535u))
      constructor_priority = later.constructor_priority;
    if (later.init_priority) init_priority = later.init_priority;
    bad_init_priority |= later.bad_init_priority;
    if (!later.export_name.empty()) export_name = later.export_name;
    if (!later.import_module.empty()) import_module = later.import_module;
    if (!later.import_name.empty()) import_name = later.import_name;
    if (later.alignas_bytes > alignas_bytes) alignas_bytes = later.alignas_bytes;
  }
  bool has_any_init_priority() const { return init_priority.has_value() || bad_init_priority; }
  u32 alignas_bytes = 0;
};

// [dcl.spec]: what a decl-specifier-seq says.
struct DeclSpec {
  u32 begin = 0;
  QualType type{};
  std::optional<u32> constrained_auto_at;  // the concept's name in a constrained placeholder
  bool has_type = false;
  bool written_type_template_id = false;
  bool is_static = false;
  bool is_extern = false;
  bool is_thread_local = false;
  bool is_inline = false;
  bool is_constexpr = false;
  bool is_consteval = false;
  bool is_constinit = false;
  std::vector<ast::AnnotationSema> annotations;
  bool is_typedef = false;  // [dcl.typedef]: the declarators declare typedef-names
  DeclAttributes attributes;
  std::optional<u32> virtual_at;
  std::optional<u32> explicit_at;
  std::optional<u32> mutable_at;
  // An elaborated-type-specifier ([dcl.type.elab]): the class it names, and where its name is.
  bool elaborated = false;
  Tk class_key = Tk::eof;
  NameId class_name{};
  u32 class_at = 0;
  bool defined_local_type = false;  // a local class or enumeration specifier
  bool anonymous_union_variable = false;
  bool ok = true;
};

// A parameter of a function declarator ([dcl.fct]), its type adjusted.
struct Param {
  QualType type{};
  NameId name{};
  u32 at = 0;
  // A function parameter pack ([dcl.fct]/23): `type` is its pack expansion; in an instantiation,
  // one element of it (`element`).
  bool pack = false;
  bool element = false;
  // Its default argument ([dcl.fct.default]): the initializer-clause converted to the parameter's
  // type, analysed here; none if it has none.
  NodeId default_arg = NodeId::none;
  std::optional<std::pair<u32, u32>> default_tokens{};
  // `this T self`: an explicit object parameter ([dcl.fct]/6), the first parameter only.
  bool explicit_object = false;
};

// What a declarator declares ([dcl.decl]): its name and type, and, for a function declarator,
// the parameters of the function type closest to the name.
struct Declarator {
  NameId name{};
  bool named = false;
  u32 name_at = 0;
  // `N::C::name`: the namespace or class the nested-name-specifier names ([dcl.meaning]).
  bool qualified = false;
  NameId qualifier{};  // its last component
  u32 qualifier_at = 0;
  sema::Sema::Scope scope{};
  u32 begin = 0;
  QualType type{};
  std::vector<Param> params;
  bool variadic = false;
  u32 ref_at = 0;
  bool has_noexcept = false;
  std::optional<Ex> noexcept_condition;
  std::optional<std::pair<u32, u32>> noexcept_tokens;
  // The tokens of a trailing return type ([dcl.fct]/2), read again for each specialization of a
  // function template whose return type substitution cannot form (#1884).
  std::optional<std::pair<u32, u32>> trailing_tokens;
  bool trailing_has_lambda = false;
  // `T x[] = {…}`: the outermost array bound is left to the initializer ([dcl.array]/8); `type`
  // is then the element type.
  bool unknown_bound = false;
  bool trailing_return = false;
  bool function = false;  // it has a parameter list of its own, not a function type from a name
  // `f<args>`: a declarator-id that is a template-id, which an explicit specialization declares
  // ([temp.expl.spec]/1); `f<>` has none.
  std::optional<std::vector<ast::TemplateArg>> template_args;
  u32 template_args_at = 0;
  std::optional<u32> replay_template_args_at;  // written arguments with deferred substitution checks
  // A GNU asm label, `__asm("_fopen")`: the symbol as written (docs/EXTENSIONS.md); empty if none.
  std::string asm_label;
  DeclAttributes attributes;
  std::vector<ast::AnnotationSema> annotations;
  bool pack = false;  // `T... x`: a declarator-id after an ellipsis ([dcl.fct]/23, [temp.param]/17)
  // Where the function declarator's first parameter is declared with `this` ([dcl.fct]/6).
  std::optional<u32> explicit_object_at;
  bool ok = true;
};

class Parser {
public:
  enum class TemplateArgumentReplay { none, variable_initializer, static_initializer, member_array_bound };

  using TypeAliasChecks = std::vector<std::pair<ast::EntityId, std::vector<ast::TemplateArg>>>;

  // `part_begin` and `part_end` delimit the part in the region; offsets in the tree count from
  // `part_begin`.
  Parser(const pp::Region& r, u32 part_begin, u32 part_end, sema::Sema& s)
      : r_(&r), begin_(part_begin), end_(part_end), i_(part_begin), s_(&s) {}

  sema::Sema& sema() { return *s_; }
  bool at_end() const { return i_ >= end_; }
  std::optional<engine::DiagnosticNote> failed_requirement;

  // ------------------------------------------------------------ tokens

  Tk kind(u32 ahead = 0) const {
    if (ahead == 0 && half_) return Tk::greater;  // the second `>` of a `>>` ([temp.names]/4)
    return i_ + ahead < end_ ? r_->tokens[i_ + ahead].kind : Tk::eof;
  }
  const Tok& tok(u32 ahead = 0) const { return r_->tokens[i_ + ahead]; }
  bool is(Tk k) const { return kind() == k; }
  u32 pos() const { return i_ - begin_; }  // the current token's offset in the part
  u32 dependent_layout_arguments() const { return dependent_layout_arguments_; }
  u32 formed_layout_arguments() const { return formed_layout_arguments_; }
  u32 deferred_argument_checks() const { return deferred_argument_checks_; }
  u32 deferred_immediate_calls() const { return deferred_immediate_calls_; }
  u32 deferred_class_immediate_calls() const { return deferred_class_immediate_calls_; }
  u32 deferred_rank_checks() const { return deferred_rank_checks_; }
  u32 deferred_alias_type_arguments() const { return deferred_alias_type_arguments_; }
  // `decltype` operands written for a signature's symbol (`DT <expression> E`, #1884, #1269).
  u32 written_decltypes() const { return written_decltype_count_; }
  // Write a dependent `decltype` operand that has no type, as a trailing return type does: an
  // alias template's type-id, which a signature naming the alias spells (#1269).
  bool write_dependent_decltypes(bool on) { return std::exchange(writing_trailing_return_, on); }
  void bump() {
    half_ = false;
    if (i_ < end_) ++i_;
  }
  bool accept(Tk k) {
    if (!is(k)) return false;
    bump();
    return true;
  }
  // A missing token is reported where it was expected: at the token before, when the next one
  // starts a new line.
  bool expect(Tk k) {
    if (accept(k)) return true;
    bool new_line = i_ >= end_ || r_->tokens[i_].has(lex::tok_flag::line_start);
    s_->diag(new_line && i_ > begin_ ? pos() - 1 : pos(), Diag::expected_token, k);
    return false;
  }

  bool expect_class_semicolon() {
    if (accept(Tk::semi)) return true;
    if (i_ == begin_ || r_->tokens[i_ - 1].kind != Tk::r_brace || !at_end()) return expect(Tk::semi);
    const auto brace = s_->diagnostic_location(pos() - 1);
    s_->emit_diagnostic({brace, sema::diag_id(Diag::expected_token), {s_->arg(Tk::semi)},
                         std::nullopt, {}, engine::DiagnosticInsertion{brace, ";"}});
    return false;
  }
  NameId name_of(const Tok& t) { return s_->ins().names.intern(r_->name(t)); }
  // `'x' is not supported yet` at `at`, naming the current token: a keyword or punctuator by its
  // spelling, an identifier by its name.
  void unsupported(u32 at) {
    if (is(Tk::identifier)) s_->diag(at, Diag::not_supported_name, name_of(tok()));
    else s_->diag(at, Diag::not_supported, kind());
  }
  bool literal_operator_ahead(u32 ahead = 0) const {
    return kind(ahead) == Tk::kw_operator && kind(ahead + 1) == Tk::string_lit;
  }
  bool lookup_id_ahead(u32 ahead = 0) const { return kind(ahead) == Tk::identifier || literal_operator_ahead(ahead); }
  std::optional<NameId> lookup_id() {
    if (is(Tk::identifier)) {
      NameId n = name_of(tok());
      bump();
      return n;
    }
    if (auto id = items::literal_operator_id(*r_, i_, end_)) {
      if (literal_at(1).ud_suffix == lex::no_name) s_->diag(pos(), Diag::deprecated_literal_operator_id);
      seek(id->end);
      return s_->ins().names.intern(lex::literal_operator_name(id->suffix));
    }
    s_->diag(pos(), Diag::invalid_literal_operator_id);
    bump();
    return std::nullopt;
  }
  // Moves to the region's token `i`, inside the part (past a class's member-specification).
  void seek(u32 i) { i_ = std::min(i, end_); }
  u32 index() const { return i_; }  // the current token's index in the region, for `seek`
  const lex::Literal& literal() const { return r_->literal(tok()); }
  const lex::Literal& literal_at(u32 ahead) const { return r_->literal(tok(ahead)); }

  // Skips to just after the next `;` at bracket depth 0, or to a `}` that closes the enclosing
  // block (not consumed).
  void skip_to_semi() {
    int depth = 0;
    while (!at_end()) {
      Tk k = kind();
      if (k == Tk::l_paren || k == Tk::l_square || k == Tk::l_brace) ++depth;
      if (k == Tk::r_paren || k == Tk::r_square || k == Tk::r_brace) {
        if (depth == 0) return;
        --depth;
      }
      bump();
      if (k == Tk::semi && depth == 0) return;
    }
  }

  // ------------------------------------------------------------ [dcl.spec]

  static bool is_class_key(Tk k) { return k == Tk::kw_class || k == Tk::kw_struct || k == Tk::kw_union; }

  static bool starts_decl_specifier(Tk k) {
    switch (k) {
    case Tk::kw_void: case Tk::kw_bool: case Tk::kw_char: case Tk::kw_short: case Tk::kw_int: case Tk::kw_long:
    case Tk::kw_signed: case Tk::kw_unsigned: case Tk::kw_const: case Tk::kw_volatile: case Tk::kw_static:
    case Tk::kw_extern: case Tk::kw_inline: case Tk::kw_constexpr: case Tk::kw_char8_t: case Tk::kw_char16_t:
    case Tk::kw_char32_t: case Tk::kw_wchar_t: case Tk::kw_float: case Tk::kw_double: case Tk::kw_auto:
    case Tk::kw__Float32: case Tk::kw__Float64:
    case Tk::kw___int128: case Tk::kw_typedef: case Tk::kw_struct: case Tk::kw_class: case Tk::kw_union: case Tk::kw_enum:
    case Tk::kw_thread_local: case Tk::kw_constinit: case Tk::kw_consteval: case Tk::kw_register:
    case Tk::kw_mutable: case Tk::kw_typename: case Tk::kw_decltype: case Tk::kw_virtual: case Tk::kw___typeof:
      return true;
    default: return false;
    }
  }

  // A type-transforming built-in here, `__remove_cv(`: its entry.
  const lex::TypeTraitInfo* transform_trait_ahead(u32 j = 0) {
    if (kind(j) != Tk::identifier || kind(j + 1) != Tk::l_paren) return nullptr;
    const lex::TypeTraitInfo* t = s_->type_trait(name_of(tok(j)));
    return t && t->transforms ? t : nullptr;
  }

  // Recognize a grouped declarator before treating `auto(...)` as a declaration
  // ([stmt.ambig]). A function or array suffix can follow the name inside the group.
  bool grouped_declarator_ahead(u32 open, u32 close, bool statement) {
    u32 next = open + 1;
    u32 groups = 0;
    while (next < close) {
      if (kind(next) == Tk::l_paren) {
        ++groups;
        ++next;
        continue;
      }
      if (auto star = member_pointer_star(next)) next = *star;
      if (kind(next) != Tk::star && kind(next) != Tk::amp && kind(next) != Tk::ampamp) break;
      next = past_attributes(next + 1);
      while (kind(next) == Tk::kw_const || kind(next) == Tk::kw_volatile ||
             kind(next) == Tk::kw___restrict || kind(next) == Tk::kw___restrict__)
        ++next;
    }
    if (qualified_ahead(next)) {
      bool saved_half = qualified_half_;
      u32 name = next;
      auto scope = nested_name(next, name);
      qualified_half_ = saved_half;
      if (!scope) return false;
      next = name;
    }
    if (kind(next) != Tk::identifier) return false;
    next = past_attributes(next + 1);
    while (next < close) {
      if (kind(next) == Tk::r_paren && groups != 0) {
        --groups;
        ++next;
      } else if (kind(next) == Tk::l_paren && params_ahead(next, statement)) {
        next = past_parentheses(next);
        while (kind(next) == Tk::kw_const || kind(next) == Tk::kw_volatile) ++next;
        if (kind(next) == Tk::amp || kind(next) == Tk::ampamp) ++next;
        if (kind(next) == Tk::kw_noexcept) {
          ++next;
          if (kind(next) == Tk::l_paren) next = past_parentheses(next);
        }
      } else if (kind(next) == Tk::l_square) {
        u32 depth = 1;
        while (++next < close && depth != 0) {
          if (kind(next) == Tk::l_square) ++depth;
          if (kind(next) == Tk::r_square) --depth;
        }
        if (depth != 0) return false;
      } else {
        return false;
      }
    }
    return next == close && groups == 0;
  }

  // `N::C auto` or `::N::C<args> auto`: a placeholder constrained by a qualified concept name.
  bool qualified_constrained_auto_ahead() {
    if (!qualified_ahead()) return false;
    u32 next = is(Tk::coloncolon) ? 1 : 0;
    while (kind(next) == Tk::identifier && kind(next + 1) == Tk::coloncolon) next += 2;
    return next > 0 && (constrained_auto_ahead(next) || constrained_auto_with_arguments_ahead(next, /*qualified=*/true));
  }
  // Whether a declaration read after `leading_return_constraint_` may keep its constrained
  // placeholder: only as the declared return type of a function ([dcl.spec.auto.general]/3);
  // a variable's is diagnosed as before.
  bool leading_return_constraint_ok(const DeclSpec& spec, QualType declared) {
    if (!spec.constrained_auto_at) return true;
    auto& types = s_->types();
    if (types.is_function(declared) && types.has_placeholder(types.rec(declared).inner)) return true;
    s_->diag(*spec.constrained_auto_at, Diag::constrained_auto_context);
    return false;
  }

  bool constrained_auto_ahead(u32 at = 0) const {
    return kind(at) == Tk::identifier && kind(at + 1) == Tk::kw_auto;
  }
  // `C<args> auto` ([dcl.spec.auto.general]/2, [temp.param]/2): a concept's template-id followed
  // by `auto`. Its token count, `auto` included.
  std::optional<u32> constrained_auto_with_arguments_ahead(u32 at = 0, bool qualified = false) {
    if (kind(at) != Tk::identifier || kind(at + 1) != Tk::less) return std::nullopt;
    u32 j = at + 2;
    int angle = 1, nested = 0;
    for (; i_ + j < end_ && angle > 0; ++j) {
      const Tk k = kind(j);
      if (k == Tk::l_paren || k == Tk::l_square || k == Tk::l_brace) ++nested;
      else if (k == Tk::r_paren || k == Tk::r_square || k == Tk::r_brace) {
        if (nested-- == 0) return std::nullopt;
      } else if (k == Tk::semi) return std::nullopt;
      else if (nested == 0 && k == Tk::less) ++angle;
      else if (nested == 0 && k == Tk::greater) --angle;
      else if (nested == 0 && k == Tk::greatergreater) angle -= 2;
    }
    if (angle != 0 || kind(j) != Tk::kw_auto || (!qualified && !s_->concept_named(name_of(tok(at)))))
      return std::nullopt;
    return j + 1 - at;
  }

  // [dcl.type.pack.index]: `T...[I]` starts a pack-index-specifier naming a type
  // template parameter pack without recording an unexpanded use of `T`.
  std::optional<u32> pack_index_type_ahead(u32 at = 0) {
    if (kind(at) != Tk::identifier || kind(at + 1) != Tk::ellipsis || kind(at + 2) != Tk::l_square) return std::nullopt;
    const auto p = s_->template_param(name_of(tok(at)));
    if (!p || p->kind != ast::TemplateArgKind::type || !p->pack) return std::nullopt;
    u32 j = at + 3, depth = 1;
    for (; i_ + j < end_; ++j) {
      if (kind(j) == Tk::l_square) ++depth;
      else if (kind(j) == Tk::r_square && --depth == 0) return j + 1;
    }
    return std::nullopt;
  }

  // A trailing return type can start with a keyword or a name denoting a type.
  bool trailing_return_type_ahead(u32 next) {
    if (kind(next) == Tk::identifier && kind(next + 1) == Tk::ellipsis && kind(next + 2) == Tk::l_square)
      return pack_index_type_ahead(next).has_value();
    return starts_decl_specifier(kind(next)) || qualified_ahead(next) || transform_trait_ahead(next) ||
           constrained_auto_ahead(next) || constrained_auto_with_arguments_ahead(next) ||
           (kind(next) == Tk::identifier && s_->class_name(name_of(tok(next))).has_value());
  }

  // A type named before the parenthesized group at `open`, as `T(x);`, `T(x) = 1;`, `T(x)[2];` or
  // `T(f)(int);`: whether the group is a grouped declarator that a declaration's end or
  // initializer follows ([stmt.ambig]). `T(x).m` and `T(x) + 1` are expressions.
  bool grouped_declaration_ahead(u32 open, bool statement) {
    u32 after = past_parentheses(open);
    if (!grouped_declarator_ahead(open, after - 1, statement)) return false;
    while (kind(after) == Tk::l_square) {
      u32 depth = 1;
      for (++after; depth != 0 && i_ + after < end_; ++after) {
        if (kind(after) == Tk::l_square) ++depth;
        else if (kind(after) == Tk::r_square) --depth;
      }
      if (depth != 0) return false;
    }
    switch (kind(after)) {
    case Tk::semi: case Tk::equal: case Tk::comma:
    case Tk::l_brace: case Tk::colon:
      return true;
    case Tk::l_paren:
      return grouped_statement_suffix(after, statement);
    default:
      return false;
    }
  }

  // In a statement a second parenthesized group can be a direct initializer.
  // Otherwise it must be a parameter clause followed by declarator syntax.
  bool grouped_statement_suffix(u32 open, bool statement = true) {
    const u32 after = past_attributes(past_parentheses(open));
    switch (kind(after)) {
    case Tk::semi: case Tk::comma:
      return true;
    case Tk::eof:
      return !statement && params_ahead(open);
    case Tk::equal: case Tk::l_brace: case Tk::kw_noexcept: case Tk::kw_const: case Tk::kw_volatile:
    case Tk::kw_requires:
      return params_ahead(open);
    case Tk::identifier:
      if (!statement) {
        const std::string_view n = r_->name(tok(after));
        if (n == "override" || n == "final") return params_ahead(open);
      }
      return false;
    case Tk::amp: case Tk::ampamp: {
      // A ref-qualifier must be followed by more declarator syntax or a
      // declaration boundary. An operand after it belongs to the expression.
      const u32 next = past_attributes(after + 1);
      switch (kind(next)) {
      case Tk::semi: case Tk::comma: case Tk::equal: case Tk::l_brace: case Tk::kw_noexcept:
      case Tk::kw_requires:
        return params_ahead(open);
      case Tk::eof:
        return !statement && params_ahead(open);
      case Tk::identifier:
        if (!statement) {
          const std::string_view n = r_->name(tok(next));
          if (n == "override" || n == "final") return params_ahead(open);
        }
        return false;
      case Tk::arrow:
        return params_ahead(open) && trailing_return_type_ahead(next + 1);
      default:
        return false;
      }
    }
    case Tk::arrow:
      return params_ahead(open) && trailing_return_type_ahead(after + 1);
    default:
      return false;
    }
  }

  // Whether a declaration starts here: a decl-specifier keyword, or a name that denotes a class
  // ([stmt.ambig]: what can be a declaration is one). In a `statement`, a member of a dependent
  // class names a type only after `typename` ([temp.res.general]/4-5); a namespace-scope or member
  // declaration may imply it. A `member` declaration declares no constructor of another class,
  // so there `N::T(x);` declares x too (#1722).
  bool bitint_ahead(u32 offset = 0) const {
    return kind(offset) == Tk::identifier && r_->name(tok(offset)) == "_BitInt" && kind(offset + 1) == Tk::l_paren;
  }
  bool complex_ahead(u32 offset = 0) const {
    return kind(offset) == Tk::identifier &&
           (r_->name(tok(offset)) == "_Complex" || r_->name(tok(offset)) == "__complex__");
  }
  bool starts_declaration(bool statement = false, bool /*member*/ = false) {
    if (is(Tk::kw_alignas) && kind(1) == Tk::l_paren) return true;
    if (bitint_ahead() || complex_ahead()) return true;
    if (transform_trait_ahead() || constrained_auto_ahead() || constrained_auto_with_arguments_ahead()) return true;
    if (qualified_constrained_auto_ahead()) return true;
    // [stmt.ambig]: `int(x) + 1;`, `int(3);` and `void();` are expressions; `int(x);`, `int(x) = 1;`
    // and `int(*f)(int);` declare.
    if (is(Tk::kw_auto) && kind(1) == Tk::l_brace) return false;
    if ((simple_type_keyword(kind()) || is(Tk::kw_auto)) && kind(1) == Tk::l_paren) {
      Tk inner = kind(2);
      if (inner == Tk::r_paren || lex::is_literal(inner)) return false;
      u32 j = 1, depth = 0;
      for (; i_ + j < end_; ++j) {
        if (kind(j) == Tk::l_paren) ++depth;
        if (kind(j) == Tk::r_paren && --depth == 0) break;
      }
      Tk after = kind(j + 1);
      if (is(Tk::kw_auto)) {
        if (!grouped_declarator_ahead(1, j, statement)) return false;
        if (statement && after == Tk::l_paren && kind(past_parentheses(j + 1)) != Tk::r_paren)
          return grouped_statement_suffix(j + 1);
      }
      return after == Tk::semi || after == Tk::equal || after == Tk::comma || after == Tk::l_square ||
             after == Tk::l_paren || after == Tk::l_brace;
    }
    if (statement && is(Tk::kw_decltype) && kind(1) == Tk::l_paren) {
      const u32 next = past_parentheses(1);
      if (kind(next) == Tk::l_brace) return false;
      if (kind(next) == Tk::l_paren) return grouped_declaration_ahead(next, statement);
    }
    if (statement && is(Tk::kw_typename) && qualified_type_ahead(1)) {
      const bool saved_half = qualified_half_;
      auto q = qualified_type(1);
      qualified_half_ = saved_half;
      if (q) {
        const u32 open = 1 + q->second;
        if (kind(open) == Tk::l_brace) return false;
        if (kind(open) == Tk::l_paren) return grouped_declaration_ahead(open, statement);
      }
    }
    if (starts_decl_specifier(kind()) && !decltype_qualifier_ahead()) return true;
    if (qualified_type_ahead()) {
      // Substitution cannot turn a dependent expression into a declaration. A direct
      // type parameter qualifier still needs `typename` in this statement context.
      if (statement && s_->instantiating() && is(Tk::identifier) && kind(1) == Tk::coloncolon) {
        const auto* parameter = s_->template_param(name_of(tok()));
        if (parameter && parameter->kind == ast::TemplateArgKind::type) return false;
      }
      bool failed_qualifier = false;
      bool dependent_member = false;
      const bool saved_deduced = std::exchange(qualified_deduced_ok_, true);
      auto q = qualified_type(0, /*checked=*/false, /*type_only=*/false, &failed_qualifier, nullptr,
                              /*template_argument=*/false, /*conversion=*/false, &dependent_member);
      qualified_deduced_ok_ = saved_deduced;
      if (failed_qualifier) return true;  // let the declaration diagnose the qualifier
      if (!q || (statement && dependent_member && s_->types().kind(q->first) == sema::TypeKind::dep_name))
        return false;
      // `N::T(x);` declares x as `int(x);` does ([stmt.ambig]).
      auto context = statement ? PointerLookahead::statement : PointerLookahead::declaration;
      return (kind(q->second) != Tk::l_paren || member_pointer_star(q->second + 1) ||
              function_pointer_declarator_ahead(q->second, context) ||
              grouped_declaration_ahead(q->second, statement)) &&
             kind(q->second) != Tk::period && kind(q->second) != Tk::l_brace;
    }
    u32 next = 1;  // the token after the type's name: after `X<…>` for a class template
    if (is(Tk::identifier) && kind(1) == Tk::less && s_->names_type_template(name_of(tok()))) next = past_template_args(1);
    else if (is(Tk::identifier) && kind(1) == Tk::ellipsis && kind(2) == Tk::l_square) {
      auto after = pack_index_type_ahead();
      if (!after) return false;
      next = *after;
    } else if (!is(Tk::identifier) || kind(1) == Tk::coloncolon ||
             (!s_->class_name(name_of(tok())) && s_->deducible_template(name_of(tok())) == EntityId::none &&
              !s_->dependent_deducible_param(name_of(tok()))))
      return false;
    // `T(args).f()` and `T{…}.m` are expressions; `T (x);` declares x ([stmt.ambig]).
    if (kind(next) == Tk::l_brace) return false;
    if (kind(next) != Tk::l_paren) return true;
    u32 j = next, depth = 0;
    for (; i_ + j < end_; ++j) {
      Tk k = kind(j);
      if (k == Tk::l_paren) ++depth;
      if (k == Tk::r_paren && --depth == 0) break;
    }
    Tk after = kind(j + 1);
    // `T (*p)(args);` and `T (&r)[3];` declare: a ptr-operator begins a nested declarator, which a
    // parameter list or a bound may follow; `T(&x).m` is an expression.
    if (kind(next + 1) == Tk::star || kind(next + 1) == Tk::amp || kind(next + 1) == Tk::ampamp ||
        member_pointer_star(next + 1))
      return after != Tk::period && after != Tk::arrow;
    if (grouped_declaration_ahead(next, statement)) return true;
    // In a block, `T(g)(h,2);` declares g. Another postfix operation after the
    // second group, as in `T(x)(h,2).m`, keeps the expression interpretation.
    if (statement && after == Tk::l_paren) {
      const Tk tail = kind(past_parentheses(j + 1));
      return (tail == Tk::semi || tail == Tk::comma) && grouped_declarator_ahead(next, j, true);
    }
    return after != Tk::period && after != Tk::arrow && after != Tk::l_paren && after != Tk::l_square;
  }

  // Return the token after a parenthesized group, or the end of the token range.
  u32 past_parentheses(u32 open) const {
    u32 depth = 1;
    for (u32 j = open + 1; i_ + j < end_; ++j) {
      if (kind(j) == Tk::l_paren) ++depth;
      if (kind(j) == Tk::r_paren && --depth == 0) return j + 1;
    }
    return end_ - i_;
  }

  enum class PointerLookahead { declaration, statement, abstract };

  // A qualified type followed by `(*name)(parameters)` can start a declaration
  // ([stmt.ambig]). Keep a functional conversion followed by a call and an operator
  // on the expression path.
  bool function_pointer_declarator_ahead(u32 open, PointerLookahead context = PointerLookahead::declaration) {
    if (kind(open) != Tk::l_paren) return false;
    bool statement = context == PointerLookahead::statement;
    u32 next = open + 1;
    u32 groups = 1;
    bool pointer = false;
    bool member_pointer = false;
    for (;;) {
      if (kind(next) == Tk::l_paren) {
        ++groups;
        ++next;
        continue;
      }
      if (auto star = member_pointer_star(next)) {
        next = *star;
        member_pointer = true;
      }
      if (kind(next) != Tk::star) break;
      pointer = true;
      next = past_attributes(next + 1);
      while (kind(next) == Tk::kw_const || kind(next) == Tk::kw_volatile ||
             kind(next) == Tk::kw___restrict || kind(next) == Tk::kw___restrict__)
        ++next;
    }
    if (!pointer) return false;
    if (context != PointerLookahead::abstract) {
      if (qualified_ahead(next)) {
        u32 name = next;
        // A template argument in the scope can itself read a qualified type name.
        bool saved_half = qualified_half_;
        auto scope = nested_name(next, name);
        qualified_half_ = saved_half;
        if (!scope) return false;
        next = name;
      }
      if (kind(next) != Tk::identifier) return false;
      next = past_attributes(next + 1);
    }
    for (; groups != 0; --groups, ++next)
      if (kind(next) != Tk::r_paren) return false;

    if (kind(next) != Tk::l_paren || (statement && !params_ahead(next, /*statement=*/true))) return false;
    u32 after = past_parentheses(next);
    if (member_pointer && (kind(after) == Tk::amp || kind(after) == Tk::ampamp)) ++after;
    switch (kind(after)) {
    case Tk::semi: case Tk::comma: case Tk::equal: case Tk::l_brace:
    case Tk::kw_noexcept: case Tk::kw_const: case Tk::kw_volatile:
      return true;
    case Tk::r_paren:
      return !statement;  // the end of an enclosing parameter list
    default:
      return false;
    }
  }

  // Whether a qualified name starts here: `::`, `N::`, or `X<…>::` ([basic.lookup.qual]).
  bool qualified_ahead(u32 start = 0) {
    if (kind(start) == Tk::coloncolon) return true;
    if (kind(start) != Tk::identifier) return false;
    if (kind(start + 1) == Tk::coloncolon) return true;
    return kind(start + 1) == Tk::less && kind(past_template_args(start + 1)) == Tk::coloncolon;
  }

  // Whether a nested-name-specifier starts here with a decltype-specifier, `decltype(e)::`
  // ([expr.prim.id.qual]). A declarator-id's does not ([dcl.meaning.general]/4), so it is not a
  // `qualified_ahead`.
  bool decltype_qualifier_ahead(u32 start = 0) const {
    return kind(start) == Tk::kw_decltype && kind(start + 1) == Tk::l_paren &&
           kind(past_parentheses(start + 1)) == Tk::coloncolon;
  }
  // Whether the qualified name of a type can start here.
  bool qualified_type_ahead(u32 start = 0) { return qualified_ahead(start) || decltype_qualifier_ahead(start); }

  // A ptr-operator can start with a nested-name-specifier. Find its `*` before doing lookup, so
  // an invalid owner still consumes the operator rather than looking like a declarator-id.
  std::optional<u32> member_pointer_star(u32 j) {
    u32 start = j;
    if (kind(j) == Tk::kw_decltype && kind(j + 1) == Tk::l_paren) {
      u32 depth = 1;
      j += 2;
      for (; depth > 0 && i_ + j < end_; ++j) {
        if (kind(j) == Tk::l_paren) ++depth;
        else if (kind(j) == Tk::r_paren) --depth;
      }
      if (kind(j) != Tk::coloncolon) return std::nullopt;
      ++j;
    } else if (kind(j) == Tk::coloncolon) {
      ++j;
    }
    while (kind(j) == Tk::identifier || kind(j) == Tk::kw_template) {
      if (kind(j) == Tk::kw_template) ++j;
      if (kind(j) != Tk::identifier) break;
      u32 after = kind(j + 1) == Tk::less ? past_template_args(j + 1) : j + 1;
      if (kind(after) != Tk::coloncolon) break;
      j = after + 1;
    }
    if (j != start && kind(j) == Tk::star) return j;
    return std::nullopt;
  }

  // `decltype(e)` [dcl.type.decltype], with `decltype` and `(` at the cursor.
  std::optional<QualType> decltype_expression_type() {
    const u32 at = pos();
    bump();
    bump();
    int saved = std::exchange(angle_, 0);
    const u32 enclosing_decltype = std::exchange(s_->decltype_unevaluated, ++s_->unevaluated);
    const bool writing = std::exchange(writing_constraint_atom_, writing_constraint_atom_ || writing_trailing_return_);
    Ex e = expression();
    const ConstId written_operand = writing_trailing_return_ && e.ok() ? written_atom(e) : ConstId::none;
    writing_constraint_atom_ = writing;
    s_->decltype_unevaluated = enclosing_decltype;
    --s_->unevaluated;
    angle_ = saved;
    bool closed = expect(Tk::r_paren);
    if (!e.ok() || !closed) return std::nullopt;
    const bool parenthesized = s_->is_parenthesized(e);
    // A dependent operand with no type yet, in a template's trailing return type: the type keeps
    // the operand as written, the specialization's symbol's `DT <expression> E`, and each
    // specialization reads the type again ([temp.deduct.general]/7, #1884).
    if (written_operand != ConstId::none && s_->dependent(e) && s_->types().is(e.type(), Builtin::dependent) &&
        !s_->ins().values.is<ast::VDepFnParam>(written_operand)) {
      ++deferred_argument_checks_;
      ++written_decltype_count_;
      return s_->types().decltype_of_value(written_operand);
    }
    // `decltype(a)` of an element of a function parameter pack, in a trailing return type's
    // expansion: its declared type, the pack's pattern ([dcl.type.decltype]/1.3; #1115).
    if (writing_trailing_return_ && !parenthesized && e.width() == 1 && s_->as<ast::Dependent>(e) &&
        written_function_packs_.contains(name_of(r_->tokens[begin_ + e.begin])))
      if (const auto pattern = s_->function_pack_pattern(name_of(r_->tokens[begin_ + e.begin]))) {
        record_written_decltype(at, e, parenthesized);
        ++deferred_argument_checks_;
        return *pattern;
      }
    if (!written_function_parameters_.empty()) record_written_decltype(at, e, parenthesized);
    if (s_->dependent(e)) {
      ++deferred_argument_checks_;
    } else {
      ++s_->unevaluated;
      e = s_->resolve_decltype_operand(e, at);
      --s_->unevaluated;
      if (!e.ok()) return std::nullopt;
    }
    return s_->decltype_of(e, parenthesized);
  }

  // `decltype(fp)` as written, for the type's ABI spelling (#1884).
  void record_written_decltype(u32 at, Ex e, bool parenthesized) {
    const auto reference = written_atom(e);
    if (!s_->ins().values.is<ast::VDepFnParam>(reference)) return;
    const std::array operands{reference, ConstId::none};
    const auto spelling = s_->ins().intern_value(ast::VWrittenOperator{
        u8(Tk::kw_decltype), s_->ins().intern_seq(std::span<const ConstId>(operands).first(parenthesized ? 2 : 1))});
    written_decltypes_.insert_or_assign(at, spelling);
  }

  // In an argument, a nested `<` can be an operator. Type-template names reached through
  // namespace lookup give a definite opener without expanding an alias or looking up a member.
  bool type_template_before(u32 less, u32 list) {
    const u32 name = less - 1;
    if (kind(name) != Tk::identifier) return false;
    u32 start = name;
    if (kind(start - 1) == Tk::kw_template) --start;
    while (start > list + 1 && kind(start - 1) == Tk::coloncolon && kind(start - 2) == Tk::identifier)
      start -= 2;
    std::optional<sema::Sema::Scope> ns;
    if (start > list + 1 && kind(start - 1) == Tk::coloncolon) {
      switch (kind(start - 2)) {
      case Tk::greater: case Tk::greatergreater: case Tk::r_paren: case Tk::r_square:
        return false;  // a qualifier whose type or arguments would need semantic analysis
      default:
        ns = sema::Sema::global_scope();
      }
    }
    if (start == name && !ns)
      return s_->current_class == ast::EntityId::none && s_->names_type_template(name_of(tok(name)));
    while (start < name && kind(start + 1) == Tk::coloncolon) {
      const NameId component = name_of(tok(start));
      ns = ns ? s_->scope_member(*ns, component) : s_->scope_named(component);
      if (!ns || !ns->ns) return false;
      start += 2;
    }
    return ns && ns->ns && s_->namespace_type_template(*ns->ns, name_of(tok(name)));
  }

  struct TemplateArgumentEnd {
    u32 next;
    bool closed;
    bool half;
  };

  // Balance angles outside delimiters. For syntactic classification, verify nested
  // openers before relying on the extent ([temp.names]/4).
  TemplateArgumentEnd template_argument_end(u32 j, bool verify_openers = false) {
    const u32 list = j;
    int angles = 0, parens = 0;
    for (; i_ + j < end_; ++j) {
      Tk k = kind(j);
      if (k == Tk::l_paren || k == Tk::l_square || k == Tk::l_brace) ++parens;
      else if ((k == Tk::r_paren || k == Tk::r_square || k == Tk::r_brace) && parens > 0) --parens;
      else if (parens == 0 && k == Tk::less) {
        if (verify_openers && j != list && !type_template_before(j, list)) {
          if (lex::is_literal(kind(j - 1))) continue;
          break;
        }
        ++angles;
      } else if (parens == 0 && k == Tk::greater && --angles == 0) return {j + 1, true, false};
      else if (parens == 0 && k == Tk::greatergreater) {
        // `>>` closes this list in its first half when only this list is open ([temp.names]/4).
        if (angles == 1) return {j, true, true};
        if ((angles -= 2) == 0) return {j + 1, true, false};
      }
      else if (parens == 0 && (k == Tk::semi || k == Tk::l_brace)) break;
    }
    return {j, false, false};
  }
  u32 past_template_args(u32 j) { return template_argument_end(j).next; }

  // `X<args>` where X is a class template ([temp.names]): the specialization's type, from the
  // name; the arguments are consumed.
  std::optional<QualType> class_template_type() {
    u32 at = pos();
    NameId name = name_of(tok());
    const ast::TemplateParamSema* tt = s_->template_template_param(name);
    const std::size_t diags = s_->diag_count();
    auto tmpl = tt ? std::nullopt : s_->type_template(name, at);
    bump();
    const u32 ranks = deferred_rank_checks_;
    const u32 qualified_types = deferred_qualified_type_arguments_;
    std::vector<sema::WrittenTemplateArgument> written;
    auto args = template_argument_list(nullptr, nullptr, /*expand_empty=*/false, nullptr, /*retain_decltype=*/false, &written);
    if (!args) return std::nullopt;
    if (tt) return s_->template_param_id(*tt, *args, at, pos(), written);  // `TT<args>` ([temp.param])
    if (s_->has_error_since(diags)) return std::nullopt;
    if (!tmpl) return s_->builtin_template_id(name, *args, at);  // `__make_integer_seq<…>`
    s_->unqualified_type_template_access(*tmpl, name, at);
    return type_template_id(*tmpl, *args, at, deferred_rank_checks_ != ranks,
                            deferred_qualified_type_arguments_ != qualified_types, written);
  }

  std::optional<QualType> type_template_id(const ast::DeclSema& tmpl, std::span<const ast::TemplateArg> args, u32 at,
                                          bool written_rank_check, bool written_qualified_type = false,
                                          std::span<const sema::WrittenTemplateArgument> written = {}) {
    // An alias can erase a dependent argument from the resulting type, but the written argument
    // still has to be valid when substituted ([temp.alias]).
    bool defer_alias = false;
    if (std::ranges::any_of(args, [&](const auto& a) { return s_->dependent(a); })) {
      bool rank_check = false;
      if (args.size() < s_->ins().seqs.size(tmpl.template_params)) {
        // An enclosing alias can erase a class specialization along with its omitted default.
        const auto params = s_->ins().seqs.elements(tmpl.template_params);
        rank_check = std::ranges::any_of(std::span(params).subspan(args.size()), [&](const ast::TemplateParamSema& p) {
          return p.rank_type_default ||
                 (p.has_default && s_->ins().values.is<ast::VDepOp>(p.default_.value) &&
                  s_->ins().values.get<ast::VDepOp>(p.default_.value).op == ast::DepOp::array_rank);
        });
      }
      if (tmpl.kind == ast::DeclKind::type_alias) {
        ++deferred_argument_checks_;
        const auto pattern = s_->questions().alias_call_pattern(tmpl.entity);
        using Kind = sema::AliasCallPattern::Kind;
        if (pattern.kind == Kind::retained || pattern.kind == Kind::may_erase) ++deferred_immediate_calls_;
        if (pattern.class_result) ++deferred_class_immediate_calls_;
        rank_check = rank_check || pattern.rank_checks;
        if (pattern.qualified_type_arguments && !in_template_id_lookahead_) ++deferred_alias_type_arguments_;
        defer_alias = type_alias_checks_ &&
                      (pattern.qualified_type_arguments || (type_alias_checks_->type_default && (rank_check || written_rank_check)));
      }
      if (rank_check) ++deferred_rank_checks_;
    }
    if (written_qualified_type && !in_template_id_lookahead_ && tmpl.kind == ast::DeclKind::type_alias &&
        s_->namespace_scoped(tmpl.entity))
      ++deferred_alias_type_arguments_;
    // A resolved template-id used as a qualifier or type argument needs satisfaction even
    // while the surrounding grammar is deciding how to use it.
    bool constraint_failed = false;
    const bool replay_partial_alias = namespace_alias_type || replayed_member_alias_type || s_->replaying_alias_type_arguments;
    // A split >> still points at the shared token. Omit it from the excerpt's range so the
    // enclosing template's closing character is left outside the highlight.
    auto type = s_->class_template_id(tmpl, args, at, pos(), /*directly_named=*/true,
                                      alias_constraints_enabled_ ? &constraint_failed : nullptr, replay_partial_alias,
                                      /*record_spelling=*/!in_template_id_lookahead_, written);
    if (type && defer_alias && !in_template_id_lookahead_)
      type_alias_checks_->checks.emplace_back(tmpl.entity, std::vector<ast::TemplateArg>(args.begin(), args.end()));
    alias_constraint_failures_ += constraint_failed;
    return type;
  }

  // What an elaborated-type-specifier naming no declared class does: at namespace scope it
  // declares the class ([basic.scope.pdecl]); set by the owner where that applies.
  std::function<std::optional<QualType>(NameId, Tk, u32)> declare_class;
  // A local type's specifier at region token `index`, which the splitter cut as an item of its
  // own: whether there is one, its type (none after an error), and the index past its `}`.
  // Set by the owner of a block.
  struct LocalType {
    std::optional<QualType> type;
    u32 end = 0;
    bool anonymous_union_variable = false;
  };
  std::function<std::optional<LocalType>(u32)> define_class, define_enum;
  bool in_typedef_linkage_class = false;

  // decl-specifier-seq ([dcl.spec.general]) with the simple-type-specifiers of [dcl.type.simple],
  // class names and elaborated-type-specifiers ([dcl.type.elab]), and the cv-qualifiers.
  DeclSpec decl_specifiers(bool in_type_id = false, std::optional<u32>* friend_at = nullptr,
                           bool allow_conversion_id = false, bool class_member = false,
                           bool allow_constrained_auto = false, bool before_lambda_front_attributes = false) {
    DeclSpec d;
    d.begin = pos();
    // A parameter-declaration's own decl-specifier-seq, not one nested in it.
    const bool parameter = std::exchange(parameter_specifiers_, false);
    const bool leading_return = std::exchange(leading_return_constraint_, false);
    // Only the outermost decl-specifier-seq a caller allows (not one inside it) can deduce.
    const bool deduced_ok = std::exchange(deduced_class_ok, false);
    int n_char = 0, n_short = 0, n_int = 0, n_long = 0, n_signed = 0, n_unsigned = 0, n_void = 0, n_bool = 0;
    int n_char8 = 0, n_char16 = 0, n_char32 = 0, n_wchar = 0, n_float = 0, n_double = 0, n_int128 = 0;
    int n_bitint = 0, n_complex = 0;
    u16 bitint_width = 0;
    bool c = false, v = false;
    std::optional<QualType> cls;  // a class-name or elaborated-type-specifier
    auto any_type = [&] {
      return cls || n_char + n_short + n_int + n_long + n_signed + n_unsigned + n_void + n_bool + n_char8 + n_char16 +
                        n_char32 + n_wchar + n_float + n_double + n_int128 + n_bitint + n_complex > 0;
    };
    auto once = [&](bool& flag, Tk k) {
      if (flag) s_->diag(pos(), Diag::duplicate_specifier, k);
      flag = true;
    };
    // A qualified type name here, taken as the type specifier.
    auto qualified_specifier = [&] {
      const auto diags = s_->diag_count();
      const auto alias_failures = alias_constraint_failures_;
      const bool saved_deduced = std::exchange(qualified_deduced_ok_, deduced_ok);
      bool terminal_template_id = false;
      auto q = qualified_type(0, true, /*type_only=*/false, nullptr, &terminal_template_id);
      qualified_deduced_ok_ = saved_deduced;
      // In a block no constructor is declared, so `N::T(x);` has a grouped declarator ([stmt.ambig]).
      // Nor in a parameter, where `N::T(x)`, `N::T(&a)[2]` and `N::T(int)` declare a parameter of
      // type `N::T`, a reference to an array of it or a function returning it ([dcl.ambig.res]).
      // A member declaration declares only the constructors of its own class, without
      // qualification, so there `N::T(x);` is a grouped declarator too; a friend can name another
      // class's constructor (#1722).
      if (q && (in_type_id || parameter || kind(q->second) != Tk::l_paren || function_pointer_declarator_ahead(q->second) ||
                (in_params_ > 0 && function_pointer_declarator_ahead(q->second, PointerLookahead::abstract)) ||
                (s_->in_function_body && in_params_ == 0 && grouped_declaration_ahead(q->second, true)) ||
                (!s_->in_function_body && in_params_ == 0 && !(friend_at && *friend_at) &&
                 grouped_declaration_ahead(q->second, false)))) {
        cls = q->first;
        d.written_type_template_id = terminal_template_id;
        take_qualified(q->second);
        return true;
      }
      if (s_->has_error_since(diags) || alias_constraint_failures_ != alias_failures) d.ok = false;
      if (!d.ok && decltype_qualifier_ahead()) {  // past `decltype(e)::n`, which was diagnosed
        for (u32 j = past_parentheses(1); j != 0; --j) bump();
        while (is(Tk::identifier) || is(Tk::coloncolon)) bump();
      }
      return false;
    };
    for (;;) {
      if (before_lambda_front_attributes && lambda_front_attributes_ahead()) break;
      // A standard attribute after a decl-specifier-seq appertains to its type ([dcl.spec.general]).
      const bool annotation_type_context = in_type_id || pos() != d.begin;
      if (skip_attributes(&d.attributes, attr_gnu, nullptr, annotation_type_context)) continue;
      Tk k = kind();
      switch (k) {
      case Tk::kw_void: ++n_void; break;
      case Tk::kw_bool: ++n_bool; break;
      case Tk::kw_char: ++n_char; break;
      case Tk::kw_char8_t: ++n_char8; break;
      case Tk::kw_char16_t: ++n_char16; break;
      case Tk::kw_char32_t: ++n_char32; break;
      case Tk::kw_wchar_t: ++n_wchar; break;
      case Tk::kw_float: ++n_float; break;  // types only: their values are #201
      case Tk::kw_double: ++n_double; break;
      case Tk::kw__Float32: case Tk::kw__Float64: {
        const Builtin b = k == Tk::kw__Float32 ? Builtin::float32 : Builtin::float64;
        if (!ast::supports_extended_float(b, s_->compatibility()) || !s_->world().target.has(b)) {
          s_->diag(pos(), Diag::extended_float_not_supported);
          d.ok = false;
        } else if (any_type()) {
          s_->diag(pos(), Diag::conflicting_specifiers, k);
          d.ok = false;
        }
        cls = s_->builtin(b);
        break;
      }
      case Tk::kw___int128: ++n_int128; break;  // docs/EXTENSIONS.md
      case Tk::kw_short: ++n_short; break;
      case Tk::kw_int: ++n_int; break;
      case Tk::kw_long: ++n_long; break;
      case Tk::kw_signed: ++n_signed; break;
      case Tk::kw_unsigned: ++n_unsigned; break;
      case Tk::kw_const: once(c, k); break;
      case Tk::kw_volatile: once(v, k); break;
      case Tk::kw_static: once(d.is_static, k); break;
      case Tk::kw_extern:
        if (kind(1) == Tk::string_lit) goto done;  // a linkage-specification, not a specifier
        once(d.is_extern, k);
        break;
      case Tk::kw_inline: once(d.is_inline, k); break;
      case Tk::kw_thread_local:
        if (!s_->world().target.is_wasm()) {
          s_->diag(pos(), Diag::not_supported, k);
          d.ok = false;
          break;
        }
        once(d.is_thread_local, k);
        break;
      case Tk::kw_alignas: {
        if (in_type_id || class_member || parameter || kind(1) != Tk::l_paren) goto done;
        const u32 at = pos();
        bump();  // alignas
        bump();  // (
        u32 bytes = 0;
        const u32 arg_back = i_;
        bool parsed_type = false;
        if (starts_type_id()) {
          const std::size_t n_diags = s_->diag_count();
          if (auto ty = type_id(); ty && accept(Tk::r_paren)) {
            parsed_type = true;
            if (!s_->types().is_dependent(*ty)) {
              if (Ex a = s_->size_of(*ty, /*align=*/true, at, pos()); a.ok()) {
                if (const auto lit = s_->as<ast::Literal>(a); lit && s_->ins().values.is<ast::VInt>(lit->value))
                  bytes = u32(s_->ins().values.get<ast::VInt>(lit->value).bits.lo);
              }
            }
          } else {
            s_->truncate_diags(n_diags);
            i_ = arg_back;
          }
        }
        if (!parsed_type) {
          Ex e = s_->promote(constant_expression());
          if (!expect(Tk::r_paren)) {
            d.ok = false;
            goto done;
          }
          if (!e.ok()) {
            d.ok = false;
            goto done;
          }
          if (!s_->dependent(e)) {
            const auto value = s_->types().is_integral(e.type()) ? sema::Evaluator(*s_, questions()).evaluate(e).value
                                                                 : std::nullopt;
            if (!value || !s_->ins().values.is<ast::VInt>(*value)) {
              s_->diag(at, Diag::class_alignment_not_constant);
              d.ok = false;
              goto done;
            }
            const auto bits = s_->ins().values.get<ast::VInt>(*value).bits;
            if (bits.hi != 0 || bits.lo > (u64{1} << 29) || (bits.lo != 0 && !std::has_single_bit(bits.lo))) {
              s_->diag(at, Diag::gnu_alignment_invalid);
              d.ok = false;
              goto done;
            }
            bytes = u32(bits.lo);
          }
        }
        if (bytes > d.attributes.alignas_bytes) d.attributes.alignas_bytes = bytes;
        continue;
      }
      case Tk::kw_explicit:
        if (!class_member || !allow_conversion_id || kind(1) == Tk::l_paren) goto done;
        if (d.explicit_at) {
          s_->diag(pos(), Diag::duplicate_specifier, k);
          d.ok = false;
        } else {
          d.explicit_at = pos();
        }
        break;
      case Tk::kw_mutable:
        if (!class_member) {
          s_->diag(pos(), Diag::mutable_placement);
          d.ok = false;
        } else if (d.mutable_at) {
          s_->diag(pos(), Diag::duplicate_specifier, k);
          d.ok = false;
        } else {
          d.mutable_at = pos();
        }
        break;
      case Tk::kw_virtual:
        if (!class_member) {
          s_->diag(pos(), Diag::virtual_placement);
          d.ok = false;
        } else if (d.virtual_at) {
          s_->diag(pos(), Diag::duplicate_specifier, k);
          d.ok = false;
        } else {
          d.virtual_at = pos();
        }
        break;
      case Tk::kw_friend:
        if (!friend_at) goto done;
        if (*friend_at) s_->diag(pos(), Diag::duplicate_specifier, k);
        else *friend_at = pos();
        break;
      case Tk::kw_auto:
        // A placeholder type ([dcl.spec.auto]), deduced from an initializer or a return statement.
        if (any_type()) {
          s_->diag(pos(), Diag::conflicting_specifiers, k);
          d.ok = false;
          break;
        }
        cls = s_->types().placeholder(false);
        break;
      case Tk::kw_decltype: {
        if (any_type() && member_pointer_star(0)) goto done;
        // `decltype(auto)` ([dcl.spec.auto]) and `decltype(e)` ([dcl.type.decltype]).
        if (!any_type() && kind(1) == Tk::l_paren && kind(2) == Tk::kw_auto && kind(3) == Tk::r_paren) {
          cls = s_->types().placeholder(true);
          bump();
          bump();
          bump();
          break;
        }
        // An opening delimiter after `auto` starts a functional conversion expression.
        if (!any_type() && kind(1) == Tk::l_paren && kind(2) == Tk::kw_auto &&
            kind(3) != Tk::l_paren && kind(3) != Tk::l_brace) {  // `decltype(auto` without `)`
          s_->diag(pos() + 3, Diag::expected_token, Tk::r_paren);
          d.ok = false;
          goto done;
        }
        if (any_type() || kind(1) != Tk::l_paren) {
          s_->diag(pos(), Diag::not_supported, k);
          d.ok = false;
          goto done;
        }
        if (decltype_qualifier_ahead()) {  // `decltype(e)::type` ([dcl.type.simple])
          if (qualified_specifier()) continue;
          goto done;
        }
        cls = decltype_expression_type();
        if (!cls) {
          d.ok = false;
          goto done;
        }
        continue;
      }
      case Tk::kw___typeof: {
        // GNU `__typeof(type-id)`, or `__typeof(e)`: the type of `e`, its cv-qualifiers kept,
        // without a reference, as GCC and Clang have it (docs/EXTENSIONS.md, #2117).
        if (any_type() || kind(1) != Tk::l_paren) {
          s_->diag(pos(), Diag::not_supported, k);
          d.ok = false;
          goto done;
        }
        const u32 at = pos();
        const u32 saved = i_;
        bump();
        bump();
        const bool type = starts_type_id();
        i_ = saved;
        half_ = false;
        if (type) {
          bump();
          bump();
          cls = type_id();
          if (!cls || !expect(Tk::r_paren)) {
            d.ok = false;
            goto done;
          }
          continue;
        }
        auto t = decltype_expression_type();
        cls = t ? s_->trait_type(lex::TypeTrait::remove_reference_t, *t, at) : std::nullopt;
        if (!cls) {
          d.ok = false;
          goto done;
        }
        continue;
      }
      case Tk::kw_constexpr: once(d.is_constexpr, k); break;
      case Tk::kw_consteval: once(d.is_consteval, k); break;
      case Tk::kw_constinit: once(d.is_constinit, k); break;
      case Tk::kw_typedef: once(d.is_typedef, k); break;
      case Tk::kw_enum:
        if (define_enum) {
          const u32 at = pos();
          if (auto local = define_enum(index())) {
            seek(local->end);
            d.defined_local_type = true;
            if (!local->type || any_type()) {
              if (local->type) s_->diag(at, Diag::conflicting_specifiers, k);
              d.ok = false;
              goto done;
            }
            cls = *local->type;
            continue;
          }
        }
        if (qualified_ahead(1)) {
          const u32 at = pos();
          const auto diags = s_->diag_count();
          bump();
          u32 next = 0;
          auto scope = nested_name(0, next, /*member_pointer=*/false, /*checked=*/true,
                                   QualifierLookup::elaborated_enum, /*check_injected_access=*/true);
          if (scope && kind(next) == Tk::identifier && kind(next + 1) != Tk::less &&
              !s_->has_error_since(diags) && !any_type()) {
            if (auto t = s_->qualified_elaborated_enum(*scope, name_of(tok(next)), pos() + next)) {
              cls = *t;
              qualified_half_ = false;
              take_qualified(next + 1);
              continue;
            }
          }
          if (!s_->has_error_since(diags)) s_->diag(at, Diag::expected_type_specifier);
          d.ok = false;
          goto done;
        }
        if (kind(1) == Tk::identifier && kind(2) != Tk::l_brace && kind(2) != Tk::colon) {
          // An elaborated-type-specifier naming an enumeration ([dcl.type.elab]).
          bump();
          const std::size_t diags_before = s_->diag_count();
          auto t = s_->class_name(name_of(tok()), true, false, pos());
          if (s_->has_error_since(diags_before)) {
            d.ok = false;
          } else if (!t && s_->class_name(name_of(tok()), true)) {  // [dcl.type.elab]/2
            s_->diag(pos(), Diag::elaborated_typedef, name_of(tok()));
            d.ok = false;
          } else if (!t || !s_->types().is_enum(*t)) {
            s_->diag(pos(), Diag::not_a_type, name_of(tok()));
            d.ok = false;
          } else {
            cls = t;
          }
          break;
        }
        s_->diag(pos(), Diag::not_supported, k);  // an enum-specifier where a type is named
        d.ok = false;
        goto done;
      case Tk::kw_typename: {
        // `typename nested-name-specifier identifier` ([temp.res.general]/5): a type, dependent
        // until the template is instantiated.
        u32 at = pos();
        bump();
        const auto alias_failures = alias_constraint_failures_;
        const auto diagnosed = s_->diagnosed_constant_calls;
        const auto diags = s_->diag_count();
        bool terminal_template_id = false;
        auto q = qualified_type_ahead() ? qualified_type(0, true, /*type_only=*/false, nullptr, &terminal_template_id)
                                        : std::nullopt;
        if (!q || any_type()) {
          if (alias_constraint_failures_ == alias_failures && diagnosed == s_->diagnosed_constant_calls &&
              (q || !s_->has_error_since(diags)))
            s_->diag(at, Diag::expected_type_specifier);
          d.ok = false;
          goto done;
        }
        cls = q->first;
        d.written_type_template_id = terminal_template_id;
        take_qualified(q->second);
        continue;
      }
      case Tk::kw_struct:
      case Tk::kw_class:
      case Tk::kw_union: {
        u32 at = pos();
        if (define_class && !qualified_ahead(1)) {
          if (auto local = define_class(index())) {
            seek(local->end);
            if (!local->type) {
              d.ok = false;
              goto done;
            }
            if (any_type()) {
              s_->diag(at, Diag::conflicting_specifiers, k);
              d.ok = false;
              goto done;
            }
            cls = *local->type;
            d.defined_local_type = true;
            d.anonymous_union_variable = local->anonymous_union_variable;
            continue;
          }
        }
        if (qualified_ahead(1)) {
          bump();
          const std::size_t diags = s_->diag_count();
          bool terminal_template_id = false;
          auto q = qualified_type(0, /*checked=*/true, /*type_only=*/true, nullptr, &terminal_template_id);
          if (!q || !s_->types().is_class(q->first) || s_->is_union_type(q->first) != (k == Tk::kw_union) ||
              any_type()) {
            if (s_->diag_count() == diags) s_->diag(at, Diag::expected_type_specifier);
            d.ok = false;
            goto done;
          }
          cls = q->first;
          d.written_type_template_id = terminal_template_id;
          take_qualified(q->second);
          continue;
        }
        // A class-specifier where a type is named (a local or unnamed class) is not supported yet.
        const u32 after_attrs = past_attributes(1);
        if (after_attrs != 1 && (in_type_id || kind(after_attrs + 1) != Tk::semi)) {
          s_->diag(at + 1, Diag::attributes_not_allowed);
          d.ok = false;
          goto done;
        }
        // `class-key simple-template-id` ([dcl.type.elab]/1): a specialization of a class template
        // or template template parameter, as in `friend struct hash<V>;` (#2096). The class-key
        // agrees with the template's (/4).
        if (kind(1) == Tk::identifier && kind(2) == Tk::less &&
            (s_->template_template_param(name_of(tok(1))) ||
             [&] {
               const auto t = s_->type_template(name_of(tok(1)));
               return t && t->kind == ast::DeclKind::class_;
             }())) {
          bump();
          const NameId n = name_of(tok());
          const u32 name_at = pos();
          auto t = class_template_type();
          if (!t) {
            d.ok = false;
            goto done;
          }
          if (s_->types().is_class(*t) && s_->is_union_type(*t) != (k == Tk::kw_union)) {
            s_->diag(name_at, Diag::conflicting_declaration, n);
            d.ok = false;
            goto done;
          }
          if (any_type()) {
            s_->diag(at, Diag::conflicting_specifiers, k);
            d.ok = false;
            goto done;
          }
          cls = t;
          d.written_type_template_id = true;
          continue;  // the arguments are consumed
        }
        if (kind(after_attrs) != Tk::identifier || kind(after_attrs + 1) == Tk::l_brace ||
            kind(after_attrs + 1) == Tk::colon || kind(after_attrs + 1) == Tk::coloncolon) {
          s_->diag(at, Diag::not_supported, k);
          d.ok = false;
          goto done;
        }
        bump();
        skip_attributes(nullptr, attr_std | attr_gnu, &d.annotations);
        NameId n = name_of(tok());
        u32 name_at = pos();
        bump();
        const std::size_t diags_before = s_->diag_count();
        auto t = s_->class_name(n, true, false, name_at);
        if (s_->has_error_since(diags_before)) {
          d.ok = false;
          continue;
        }
        if (!t && s_->class_name(n, true)) {  // [dcl.type.elab]/2
          s_->diag(name_at, Diag::elaborated_typedef, n);
          d.ok = false;
          continue;
        }
        if (t && !is(Tk::semi) && (!s_->types().is_class(*t) || s_->is_union_type(*t) == !(k == Tk::kw_union))) {
          s_->diag(name_at, Diag::conflicting_declaration, n);
          d.ok = false;
          continue;
        }
        const std::size_t diags = s_->diag_count();
        if (!t && declare_class) t = declare_class(n, k, name_at);
        if (!t) {
          if (s_->diag_count() == diags) s_->diag(name_at, Diag::not_a_type, n);
          d.ok = false;
        } else if (any_type()) {
          s_->diag(at, Diag::conflicting_specifiers, k);
          d.ok = false;
        } else {
          cls = t;
          d.elaborated = true;
          d.class_key = k;
          d.class_name = n;
          d.class_at = name_at;
        }
        continue;
      }
      case Tk::coloncolon:
      case Tk::identifier:
        if (complex_ahead()) {
          ++n_complex;
          break;
        }
        if (bitint_ahead()) {
          const u32 at = pos();
          bump();  // _BitInt
          bump();  // (
          Ex e = s_->promote(constant_expression());
          if (!expect(Tk::r_paren) || !e.ok()) {
            d.ok = false;
            goto done;
          }
          const auto value = s_->types().is_integral(e.type()) ? sema::Evaluator(*s_, questions()).evaluate(e).value
                                                               : std::nullopt;
          if (!value || !s_->ins().values.is<ast::VInt>(*value)) {
            s_->diag(at, Diag::not_constant);
            d.ok = false;
            goto done;
          }
          const auto bits = s_->ins().values.get<ast::VInt>(*value).bits;
          if (bits.hi != 0 || bits.lo == 0 || bits.lo > 128) {
            s_->diag(at, Diag::conflicting_specifiers, Tk::kw_int);
            d.ok = false;
            goto done;
          }
          ++n_bitint;
          bitint_width = u16(bits.lo);
          continue;
        }
        if (!any_type()) {
          if (((in_type_id && allow_constrained_auto) || leading_return) && qualified_ahead()) {
            u32 next = is(Tk::coloncolon) ? 1 : 0;
            while (kind(next) == Tk::identifier && kind(next + 1) == Tk::coloncolon) next += 2;
            const bool simple = constrained_auto_ahead(next);
            if (simple || constrained_auto_with_arguments_ahead(next, /*qualified=*/true)) {
              const u32 at = pos() + next;
              const NameId name = name_of(tok(next));
              u32 consumed = 0;
              const auto scope = nested_name(0, consumed);
              if (!scope || !scope->ns || consumed != next) {
                s_->diag(at, Diag::not_a_concept, name);
                d.ok = false;
                goto done;
              }
              for (u32 j = 0; j <= next; ++j) bump();
              const auto concept_ = s_->placeholder_concept(name, at, scope->ns);
              auto args = simple ? std::optional{std::vector<ast::TemplateArg>{}} : template_argument_list();
              if (!concept_ || !args || !expect(Tk::kw_auto)) {
                d.ok = false;
                goto done;
              }
              cls = s_->types().placeholder(false, *concept_, s_->ins().intern_seq(std::span<const ast::TemplateArg>(*args)));
              d.constrained_auto_at = at;
              continue;
            }
          }
          if (constrained_auto_ahead()) {
            const u32 at = pos();
            const NameId name = name_of(tok());
            bump();
            bump();
            if (!leading_return &&
                (!allow_constrained_auto || (!in_type_id && s_->templated() && !placeholder_params && !inventing()))) {
              s_->diag(at, Diag::constrained_auto_context);
              d.ok = false;
              goto done;
            }
            auto concept_ = s_->placeholder_concept(name, at);
            if (!concept_) {
              d.ok = false;
              goto done;
            }
            cls = s_->types().placeholder(false, *concept_);
            d.constrained_auto_at = at;
            continue;
          }
          if (constrained_auto_with_arguments_ahead()) {
            const u32 at = pos();
            const NameId name = name_of(tok());
            bump();
            auto concept_ = s_->placeholder_concept(name, at);
            auto args = template_argument_list();
            if (!concept_ || !args || !expect(Tk::kw_auto)) {
              d.ok = false;
              goto done;
            }
            if (!leading_return &&
                (!allow_constrained_auto || (!in_type_id && s_->templated() && !placeholder_params && !inventing()))) {
              s_->diag(at, Diag::constrained_auto_context);
              d.ok = false;
              goto done;
            }
            cls = s_->types().placeholder(false, *concept_, s_->ins().intern_seq(std::span<const ast::TemplateArg>(*args)));
            d.constrained_auto_at = at;
            continue;
          }
          // A type-transforming built-in, `__remove_cv(T)` (docs/EXTENSIONS.md).
          if (const lex::TypeTraitInfo* tr = transform_trait_ahead()) {
            u32 at = pos();
            bump();
            bump();
            auto t = type_id();
            if (!t || !expect(Tk::r_paren)) {
              d.ok = false;
              goto done;
            }
            cls = s_->trait_type(tr->trait, *t, at);
            if (!cls) {
              d.ok = false;
              goto done;
            }
            if (writing_gcc_template_signature_ && !s_->types().is_dependent(*t) &&
                tr->name != "__remove_const" && tr->name != "__remove_volatile" && tr->name != "__remove_reference_t")
              cls = s_->ins().intern_type(ast::SWrittenTransform{*cls, *t, u8(tr->trait)});
            continue;
          }
          if (qualified_ahead()) {
            // `N::C`, `::C`, `C::E`, `X<T>::E` ([dcl.type.simple]).
            if (qualified_specifier()) continue;
            goto done;
          }
          if (kind(1) == Tk::less && s_->names_type_template(name_of(tok()))) {
            auto t = class_template_type();
            if (!t) {
              d.ok = false;
              goto done;
            }
            cls = t;
            d.written_type_template_id = true;
            continue;  // the arguments are consumed
          }
          // A pack-index-specifier `T...[I]` ([dcl.type.pack.index]).
          if (kind(1) == Tk::ellipsis && kind(2) == Tk::l_square) {
            cls = pack_index_specifier();
            if (!cls) {
              d.ok = false;
              goto done;
            }
            continue;
          }
          if (kind(1) != Tk::coloncolon)
            if (auto t = s_->class_name(name_of(tok()), false, true, pos())) {
              cls = t;
              break;
            }
          // A class template's name without arguments: a placeholder for a deduced class type
          // ([dcl.type.class.deduct]), where the caller allows one.
          if (deduced_ok && kind(1) != Tk::coloncolon && kind(1) != Tk::less) {
            if (EntityId templ = s_->deducible_template(name_of(tok())); templ != EntityId::none) {
              cls = s_->types().deduced_class(templ);
              break;
            }
            // A type template template parameter not bound yet: the deduced type is dependent.
            if (s_->dependent_deducible_param(name_of(tok()))) {
              cls = s_->builtin(Builtin::dependent);
              break;
            }
          }
        }
        goto done;
      default:
        if (starts_decl_specifier(k)) {
          s_->diag(pos(), Diag::not_supported, k);
          d.ok = false;
          break;
        }
        goto done;
      }
      bump();
    }
  done:
    if (d.is_static && d.is_extern) {  // [dcl.stc]/1
      s_->diag(d.begin, Diag::storage_class_conflict);
      d.ok = false;
    }
    // [dcl.typedef]/1: `typedef` is combined only with type-specifiers.
    if (d.is_typedef && (d.is_static || d.is_extern || d.is_thread_local || d.is_inline || d.is_constexpr || d.is_consteval ||
                         d.is_constinit || d.virtual_at || d.explicit_at)) {
      s_->diag(d.begin, Diag::conflicting_specifiers, Tk::kw_typedef);
      d.ok = false;
    }
    if (int(d.is_constexpr) + int(d.is_consteval) + int(d.is_constinit) > 1) {  // [dcl.spec]/2
      s_->diag(d.begin, Diag::constexpr_specifiers);
      d.ok = false;
    }
    // [dcl.type.general]: the combinations of simple-type-specifiers, as in its table.
    int total = n_char + n_short + n_int + n_long + n_signed + n_unsigned + n_void + n_bool + n_char8 + n_char16 +
                n_char32 + n_wchar + n_float + n_double + n_int128 + n_bitint + n_complex;
    if (cls) {
      if (total > 0) {
        s_->diag(d.begin, Diag::conflicting_specifiers, Tk::kw_int);
        d.ok = false;
      }
      d.has_type = true;
      d.type = s_->types().add_cv(*cls, sema::Cv((c ? 1 : 0) | (v ? 2 : 0)));
      return d;
    }
    if (total == 0) {
      if (allow_conversion_id && !c && !v && conversion_id_ahead()) return d;
      if (d.ok) s_->diag(d.begin, Diag::missing_type_specifier);
      d.ok = false;
      d.type = s_->builtin(Builtin::int_);
      return d;
    }
    if (n_bitint > 0) {
      const int sign = n_signed + n_unsigned;
      const int others = n_void + n_bool + n_char8 + n_char16 + n_char32 + n_wchar + n_char + n_short + n_int +
                         n_long + n_float + n_double + n_int128 + n_complex;
      const bool is_signed = n_unsigned == 0;
      if (n_bitint != 1 || sign > 1 || others != 0 || (is_signed && bitint_width < 2)) {
        s_->diag(d.begin, Diag::conflicting_specifiers, Tk::kw_int);
        d.ok = false;
        d.type = s_->builtin(Builtin::int_);
        return d;
      }
      d.has_type = true;
      d.type = s_->types().add_cv(s_->types().bit_int(bitint_width, is_signed), sema::Cv((c ? 1 : 0) | (v ? 2 : 0)));
      return d;
    }
    std::optional<Builtin> b;
    int sign = n_signed + n_unsigned;
    int others = n_void + n_bool + n_char8 + n_char16 + n_char32 + n_wchar;
    if (n_signed > 1 || n_unsigned > 1 || sign > 1 || n_long > 2 || n_short > 1 || n_int > 1 || n_char > 1 || others > 1 ||
        n_int128 > 1 || n_complex > 1) {
    } else if (n_complex == 1) {
      if (others + n_char + n_short + n_int + n_int128 + sign == 0) {
        if (n_float == 1 && n_double == 0 && n_long == 0) b = Builtin::float_;
        else if (n_float == 0 && n_double <= 1 && n_long == 1) b = Builtin::long_double;
        else if (n_float == 0 && n_double <= 1 && n_long == 0) b = Builtin::double_;
      }
    } else if (n_int128 == 1) {
      // `__int128` alone or with `signed` or `unsigned`, as GCC and Clang have it.
      if (others + n_char + n_short + n_int + n_long + n_float + n_double == 0)
        b = n_unsigned ? Builtin::unsigned_int128 : Builtin::int128;
    } else if (n_float + n_double > 0) {
      // `float`, `double`, `long double` alone ([dcl.type.general]).
      if (n_float + n_double == 1 && others + n_char + n_short + n_int + sign == 0 && n_long <= n_double)
        b = n_float ? Builtin::float_ : n_long ? Builtin::long_double : Builtin::double_;
    } else if (others == 1) {
      if (n_char + n_short + n_int + n_long + sign == 0)
        b = n_void ? Builtin::void_ : n_bool ? Builtin::bool_ : n_char8 ? Builtin::char8_t_ : n_char16 ? Builtin::char16_t_
          : n_char32 ? Builtin::char32_t_ : Builtin::wchar_t_;
    } else if (n_char == 1) {
      if (n_short + n_int + n_long == 0)
        b = n_signed ? Builtin::signed_char : n_unsigned ? Builtin::unsigned_char : Builtin::char_;
    } else if (n_short == 1) {
      if (n_long == 0) b = n_unsigned ? Builtin::unsigned_short : Builtin::short_;
    } else if (n_long == 1) {
      b = n_unsigned ? Builtin::unsigned_long : Builtin::long_;
    } else if (n_long == 2) {
      b = n_unsigned ? Builtin::unsigned_long_long : Builtin::long_long;
    } else {
      b = n_unsigned ? Builtin::unsigned_int : Builtin::int_;
    }
    if (!b) {
      s_->diag(d.begin, Diag::conflicting_specifiers, Tk::kw_int);
      d.ok = false;
      b = Builtin::int_;
    }
    d.has_type = true;
    QualType base_ty = n_complex == 1 ? s_->types().complex(s_->builtin(*b)) : s_->builtin(*b);
    d.type = s_->types().add_cv(base_ty, sema::Cv((c ? 1 : 0) | (v ? 2 : 0)));
    return d;
  }

  // ------------------------------------------------------------ [dcl.decl]

  // One level of a declarator: its ptr-operators, then either a declarator-id or a parenthesized
  // declarator, then its function and array suffixes.
  struct Suffix {
    bool function = false;
    std::vector<Param> params;
    std::vector<NameId> empty_packs;  // function parameter packs instantiated with no element
    bool variadic = false;
    sema::Cv cv = sema::Cv::none;  // a member function's cv-qualifier-seq ([dcl.fct])
    ast::RefQual ref = ast::RefQual::none;
    u32 ref_at = 0;
    bool has_noexcept = false;
    std::optional<Ex> noexcept_condition;
    std::optional<std::pair<u32, u32>> noexcept_tokens;
    // A named function's own specification in a template, which each specialization decides: its
    // written type keeps the potentially-throwing form, as its redeclarations' do.
    bool deferred_exception = false;
    u64 bound = 0;
    bool unknown_bound = false;  // an array suffix with an omitted bound ([dcl.array])
    // A value-dependent bound ([temp.dep.constexpr]), kept for the type's pattern.
    std::optional<sema::ConstId> dependent_bound;
    std::optional<QualType> trailing;  // `-> T`: the trailing return type ([dcl.fct]/2)
    std::optional<std::pair<u32, u32>> trailing_tokens;  // its tokens
    bool trailing_has_lambda = false;
    std::optional<u32> explicit_object_at;  // its first parameter's `this` ([dcl.fct]/6)
  };
  struct Level {
    // ptr-operators, outermost first ([dcl.ptr], [dcl.mptr], [dcl.ref]).
    struct PtrOp {
      Tk op;
      sema::Cv cv;
      u32 at;
      std::optional<QualType> owner;
      std::optional<u32> restrict_at;
    };
    std::vector<PtrOp> pointers;
    std::unique_ptr<Level> inner;
    std::optional<QualType> conversion_target;
    NameId name{};
    bool named = false;
    u32 name_at = 0;
    bool qualified = false;
    NameId qualifier{};
    u32 qualifier_at = 0;
    sema::Sema::Scope scope{};
    std::optional<std::vector<ast::TemplateArg>> template_args;
    u32 template_args_at = 0;
    std::optional<u32> replay_template_args_at;
    bool pack = false;
    DeclAttributes attributes;
    std::vector<ast::AnnotationSema> annotations;
    std::vector<Suffix> suffixes;
  };

  enum class NamedExceptionSpec { ordinary, class_member, deferred_class_member, defaulted_assignment, member_template };

  // The type of `this` in a member function declarator's trailing return type, after its
  // cv-qualifier-seq ([expr.prim.this]/3, [class.mfct.non.static]/2): a non-static member's in its
  // class (`member_object_class`), or a qualified declarator's that names a non-static member
  // function of a complete class. None for an explicit object member function.
  std::optional<QualType> declarator_object(const Level& l, const Suffix& suffix) {
    if (suffix.explicit_object_at) return std::nullopt;
    auto& types = s_->types();
    std::optional<QualType> cls = member_object_class;
    if (l.qualified) {
      cls = std::nullopt;
      if (!l.scope.type || !types.is_class(*l.scope.type)) return std::nullopt;
      const sema::ClassRec* cr = s_->class_rec(types.class_of(*l.scope.type));
      if (!cr || !std::ranges::any_of(cr->members, [&](const sema::MemberDeclRec& m) {
            return m.name == l.name && m.is_function && !m.is_static;
          }))
        return std::nullopt;
      cls = ast::without_cv(*l.scope.type);
    }
    if (!cls) return std::nullopt;
    return types.pointer(types.add_cv(*cls, suffix.cv));
  }
  enum class MemberArrayBounds { none, sizeof_type, nested_layout };

  // declarator, or abstract-declarator when `abstract` ([dcl.decl.general], [dcl.name]).
  Declarator declarator(QualType base, bool abstract, bool typedef_ = false, bool conversion = false,
                        NamedExceptionSpec named_exception = NamedExceptionSpec::ordinary, bool defer_ref_check = false,
                        bool reject_parameter_defaults = false,
                        MemberArrayBounds member_array_bounds = MemberArrayBounds::none) {
    Declarator d;
    d.begin = pos();
    const std::size_t first_local = s_->locals().size();
    const bool in_body = s_->current_function != ast::EntityId::none;
    // In a template, a function's own noexcept-specifier is kept as tokens and evaluated for each
    // specialization when it is needed ([except.spec]/13, [temp.inst]); a member template's always,
    // and an ordinary class member's until the class is complete ([class.mem.general]). A
    // defaulted assignment operator's is deferred in both (#2098).
    const bool defer_exception = named_exception == NamedExceptionSpec::member_template ||
                                 (!typedef_ &&
                                  (named_exception == NamedExceptionSpec::deferred_class_member ||
                                   named_exception == NamedExceptionSpec::defaulted_assignment)) ||
                                 (s_->templated() && !typedef_ &&
                                  (named_exception == NamedExceptionSpec::class_member ||
                                   named_exception == NamedExceptionSpec::ordinary));
    Level top = level(abstract, d.ok, conversion, defer_exception, member_array_bounds);
    if (conversion && !top.conversion_target) {
      if (in_body) s_->discard_local_declarations(first_local);
      return d;
    }
    const Suffix* fn = nullptr;
    d.type = build(top, top.conversion_target.value_or(base), fn, d, abstract || typedef_, named_exception);
    const bool spelled_unknown_bound = std::exchange(d.unknown_bound, false);
    if (d.ok && !abstract && spelled_unknown_bound && s_->types().is_array(d.type)) {
      const sema::TypeRec array = s_->types().rec(d.type);
      if (array.bound_value == sema::ConstId::none) {
        // An outer object-array bound can be supplied by its initializer ([dcl.array]).
        d.unknown_bound = true;
        d.type = array.inner;
      }
    }
    const bool function_type = s_->types().is_function(d.type);
    // [dcl.fct]/6: only a function declarator that declares a member function names an explicit
    // object parameter, not one of a nested function type; the declaration checks the rest.
    for (const Level* level = &top; level; level = level->inner.get())
      for (const Suffix& suffix : level->suffixes)
        if (suffix.explicit_object_at && (&suffix != fn || abstract || typedef_ || !function_type)) {
          s_->diag(*suffix.explicit_object_at, Diag::explicit_object_position);
          d.ok = false;
        }
    if (member_template_name || reject_parameter_defaults) {
      for (const Level* level = &top; level; level = level->inner.get())
        for (const Suffix& suffix : level->suffixes) {
          if (&suffix == fn && !abstract && !typedef_ && function_type) continue;
          for (const Param& param : suffix.params)
            if (param.default_tokens || (reject_parameter_defaults && param.default_arg != NodeId::none)) {
              s_->diag(param.at, Diag::default_arg_not_allowed);
              d.ok = false;
            }
        }
    }
    if (fn) {
      d.function = function_type;
      // The declaring context also checks defaults in a nested function type.
      d.params = fn->params;
      d.trailing_return = fn->trailing.has_value();
      d.variadic = fn->variadic;
      d.ref_at = fn->ref_at;
      d.has_noexcept = fn->has_noexcept;
      d.noexcept_condition = fn->noexcept_condition;
      d.noexcept_tokens = fn->noexcept_tokens;
      d.trailing_tokens = fn->trailing_tokens;
      d.trailing_has_lambda = fn->trailing_has_lambda;
      d.explicit_object_at = fn->explicit_object_at;
    } else {
      d.ref_at = d.name_at;
    }
    if (!abstract && !typedef_ && function_type && !conversion && !defer_ref_check &&
        !(d.qualified && d.scope.type &&
          (s_->types().is_class(*d.scope.type) || s_->types().is_dependent(*d.scope.type))))
      d.ok = check_named_ref_qualifier(d) && d.ok;
    if (d.ok) {
      skip_attributes(&d.attributes, attr_gnu);
      if (!abstract) {
        d.asm_label = asm_label(d.ok);
        skip_attributes(&d.attributes, attr_gnu);
      }
    }
    // Prototype names support type and constant-expression checking inside this
    // declarator. They have no storage in the enclosing function's body.
    if (in_body) {
      s_->discard_local_declarations(first_local);
      d.noexcept_condition.reset();
    }
    return d;
  }

  bool check_named_ref_qualifier(const Declarator& d) {
    const ast::RefQual ref = s_->types().rec(d.type).fn_ref;
    if (ref == ast::RefQual::none) return true;
    s_->diag(d.ref_at, Diag::not_supported, ref == ast::RefQual::lvalue ? Tk::amp : Tk::ampamp);
    return false;
  }

  // Attribute-specifiers ([dcl.attr.grammar]) and GNU `__attribute__((…))`. Keep ABI
  // attributes when requested by the declaring context.
  static constexpr int attr_std = 1, attr_gnu = 2;
  int skip_attributes(DeclAttributes* declaration = nullptr, int declaration_forms = attr_std | attr_gnu,
                      std::vector<ast::AnnotationSema>* annotations = nullptr, bool annotation_type_context = false,
                      int forms = attr_std | attr_gnu) {
    int any = 0;
    for (;;) {
      bool std_attr = is(Tk::l_square) && kind(1) == Tk::l_square;
      bool gnu = is(Tk::identifier) && name_spelling() == "__attribute__" && kind(1) == Tk::l_paren;
      if (!std_attr && !gnu) return any;
      const int form = std_attr ? attr_std : attr_gnu;
      if (!(forms & form)) return any;
      any |= form;
      if (std_attr && kind(2) == Tk::equal) {
        if (s_->compatibility() == ast::Compatibility::clang)
          s_->diag(pos() + 2, Diag::attributes_not_allowed);
        if (annotations) {
          annotation_list(*annotations);
          continue;
        }
        if (annotation_type_context) s_->diag(pos() + 2, Diag::attributes_not_allowed);
      }
      if (gnu) bump();
      const u32 begin = index();
      const auto end = std_attr ? items::standard_attribute_end(*r_, begin, end_) : std::nullopt;
      if (r_->openmp && end) diagnose_openmp_attributes(begin, *end);
      bool closed = end.has_value();
      if (end) seek(*end);
      else {
        const Tk open = kind(), close = std_attr ? Tk::r_square : Tk::r_paren;
        u32 depth = 0;
        do {
          if (is(open)) ++depth;
          else if (is(close)) --depth;
          bump();
        } while (depth > 0 && !at_end());
        closed = !std_attr && depth == 0;
        // Bracket depth alone also matches a subscript containing a lambda.
        if (std_attr && depth == 0) s_->diag(begin - begin_, Diag::attribute_missing_close);
      }
      if ((annotations || annotation_type_context) && std_attr && closed) {
        if (auto mixed = annotation_in_attribute_list(begin, index()))
          s_->diag(*mixed - begin_, Diag::annotation_mixed_list);
      }
      DeclAttributes* retained = (form & declaration_forms) ? declaration : nullptr;
      if (closed && (retained || (std_attr && r_->tokens[begin + 2].kind == Tk::kw_using))) {
        if (auto scoped = read_decl_attributes(retained, *r_, begin, index(), std_attr))
          s_->diag(*scoped - begin_, Diag::qualified_attribute_with_using_prefix);
      }
    }
  }

  // An ordinary attribute's balanced argument may contain a comma followed by '='.
  std::optional<u32> annotation_in_attribute_list(u32 begin, u32 end) const {
    u32 depth = 0;
    for (u32 i = begin + 2; i < end - 2; ++i) {
      switch (r_->tokens[i].kind) {
      case Tk::l_paren: case Tk::l_square: case Tk::l_brace: case Tk::l_splice: ++depth; break;
      case Tk::r_paren: case Tk::r_square: case Tk::r_brace: case Tk::r_splice:
        if (depth == 0) return std::nullopt;
        --depth;
        break;
      case Tk::comma:
        if (depth == 0 && r_->tokens[i + 1].kind == Tk::equal) return i + 1;
        break;
      default: break;
      }
    }
    return std::nullopt;
  }

  void annotation_list(std::vector<ast::AnnotationSema>& annotations) {
    const u32 limit = index() + past_attribute_specifier(0);
    bump();
    bump();
    do {
      if (!is(Tk::equal)) {
        s_->diag(pos(), Diag::annotation_mixed_list);
        seek(limit);
        return;
      }
      const u32 at = pos();
      bump();
      sema::Sema::ImmediateReferenceScope references(*s_, /*allowed=*/true);
      Ex expression = constant_expression();
      if (accept(Tk::ellipsis)) s_->diag(at, Diag::annotation_not_supported);
      else if (expression.ok()) {
        expression = s_->rvalue(expression);
        if (expression.ok()) {
          const QualType type = sema::Types::unqualified(s_->types().canonical(expression.type()));
          if (auto value = sema::Evaluator(*s_, questions()).evaluate_annotation(expression, type)) {
            annotations.push_back({type, *value, s_->loc_base() + at, pos() - at});
          }
        }
      }
    } while (accept(Tk::comma));
    if (!expect(Tk::r_square) || !expect(Tk::r_square)) seek(limit);
  }

  // Return the first explicit namespace qualifier in an attribute-using list, if any.
  static std::optional<u32> read_decl_attributes(DeclAttributes* retained, const pp::Region& region,
                                                u32 begin, u32 end, bool scoped) {
    using enum ast::GnuVisibility;
    enum class Scope : u8 { unscoped, gnu, clang, other };
    auto token = [&](u32 at) { return region.tokens[at].kind; };
    auto named = [&](u32 at, std::string_view plain, std::string_view reserved) {
      if (token(at) != Tk::identifier) return false;
      const auto spelling = region.name(region.tokens[at]);
      return spelling == plain || spelling == reserved;
    };
    auto read_string = [&](u32 first, u32 limit) -> std::optional<std::string> {
      if (limit - first < 4 || token(first + 1) != Tk::l_paren || token(first + 2) != Tk::string_lit ||
          token(limit - 1) != Tk::r_paren)
        return std::nullopt;
      for (u32 at = first + 3; at < limit - 1; ++at)
        if (token(at) != Tk::string_lit || !region.tokens[at].has(lex::tok_flag::continued)) return std::nullopt;
      const auto& value = region.literal(region.tokens[first + 2]);
      if (value.encoding != lex::Encoding::ordinary || value.ud_suffix != lex::no_name || value.bad)
        return std::nullopt;
      std::string out;
      out.reserve(value.units.size());
      for (u32 unit : value.units) {
        if (unit > 0xffu) return std::nullopt;
        out.push_back(static_cast<char>(unit));
      }
      return out;
    };
    auto read_priority = [&](u32 first, u32 limit) -> std::optional<u32> {
      if (limit - first != 4 || token(first + 1) != Tk::l_paren || token(first + 2) != Tk::int_lit ||
          token(limit - 1) != Tk::r_paren)
        return std::nullopt;
      const auto& lit = region.literal(region.tokens[first + 2]);
      if (lit.bad || lit.overflow || lit.ud_suffix != lex::no_name || lit.value > 65535u) return std::nullopt;
      return static_cast<u32>(lit.value);
    };
    if (end - begin < 4 || token(begin + 1) != token(begin) || token(end - 2) != token(end - 1)) return std::nullopt;

    u32 entry = begin + 2;
    const u32 limit = end - 2;
    Scope using_scope = Scope::unscoped;
    if (scoped && entry + 2 < limit && token(entry) == Tk::kw_using && token(entry + 1) == Tk::identifier &&
        token(entry + 2) == Tk::colon) {
      if (named(entry + 1, "gnu", "__gnu__")) using_scope = Scope::gnu;
      else if (named(entry + 1, "clang", "__clang__")) using_scope = Scope::clang;
      else using_scope = Scope::other;
      entry += 3;
    }

    std::optional<u32> qualified;
    auto read = [&](u32 first, u32 lim) {
      if (first >= lim) return;
      if (using_scope != Scope::unscoped && lim - first >= 3 &&
          token(first) == Tk::identifier && token(first + 1) == Tk::coloncolon &&
          token(first + 2) == Tk::identifier) {
        if (!qualified) qualified = first;
        return;
      }
      if (!retained) return;
      DeclAttributes& attributes = *retained;
      Scope scope = Scope::unscoped;
      if (scoped) {
        if (using_scope != Scope::unscoped) {
          if (using_scope == Scope::other) return;
          if (lim - first >= 2 && token(first + 1) == Tk::coloncolon) return;
          scope = using_scope;
        } else {
          if (lim - first == 1 && named(first, "maybe_unused", "__maybe_unused__")) {
            attributes.maybe_unused = true;
            return;
          }
          if (lim - first < 2 || token(first + 1) != Tk::coloncolon) return;
          if (named(first, "gnu", "__gnu__")) scope = Scope::gnu;
          else if (named(first, "clang", "__clang__")) scope = Scope::clang;
          else return;
          first += 2;
        }
      }
      if (first >= lim) return;
      if (scope == Scope::unscoped || scope == Scope::gnu) {
        if (lim - first == 1 && named(first, "weak", "__weak__")) {
          attributes.weak = true;
          return;
        }
        if (lim - first == 1 && named(first, "used", "__used__")) {
          attributes.used = true;
          return;
        }
        if (named(first, "visibility", "__visibility__")) {
          if (attributes.visibility == hidden) return;
          if (auto value = read_string(first, lim)) {
            if (*value == "hidden") attributes.visibility = hidden;
            else if (*value == "default") attributes.visibility = default_;
          }
          return;
        }
        if (named(first, "constructor", "__constructor__")) {
          if (lim - first == 1) {
            if (!attributes.constructor_priority) attributes.constructor_priority = 65535u;
          } else if (auto p = read_priority(first, lim)) {
            attributes.constructor_priority = *p;
          }
          return;
        }
        if (named(first, "init_priority", "__init_priority__")) {
          if (auto p = read_priority(first, lim); p && *p >= 101u)
            attributes.init_priority = *p;
          else
            attributes.bad_init_priority = true;
          return;
        }
      }
      if (scope == Scope::unscoped || scope == Scope::clang) {
        if (named(first, "export_name", "__export_name__")) {
          if (auto value = read_string(first, lim); value && !value->empty())
            attributes.export_name = std::move(*value);
          return;
        }
        if (named(first, "import_module", "__import_module__")) {
          if (auto value = read_string(first, lim); value && !value->empty())
            attributes.import_module = std::move(*value);
          return;
        }
        if (named(first, "import_name", "__import_name__")) {
          if (auto value = read_string(first, lim); value && !value->empty())
            attributes.import_name = std::move(*value);
          return;
        }
      }
    };

    // Only complete attributes at the list's top level affect the declaration.
    std::vector<Tk> closing;
    for (u32 at = entry; at < limit; ++at) {
      switch (Tk kind = token(at)) {
      case Tk::l_square: closing.push_back(Tk::r_square); break;
      case Tk::l_paren: closing.push_back(Tk::r_paren); break;
      case Tk::l_brace: closing.push_back(Tk::r_brace); break;
      case Tk::l_splice: closing.push_back(Tk::r_splice); break;
      case Tk::r_square: case Tk::r_paren: case Tk::r_brace: case Tk::r_splice:
        if (closing.empty() || closing.back() != kind) return qualified;
        closing.pop_back();
        break;
      case Tk::comma:
        if (closing.empty()) {
          read(entry, at);
          entry = at + 1;
        }
        break;
      default: break;
      }
    }
    if (closing.empty()) read(entry, limit);
    return qualified;
  }

  u32 past_attribute_specifier(u32 ahead) const {
    Tk open = kind(ahead), close = open == Tk::l_square ? Tk::r_square : Tk::r_paren;
    if (open == Tk::l_square && kind(ahead + 1) == Tk::l_square)
      if (auto end = items::standard_attribute_end(*r_, index() + ahead, end_)) return *end - index();
    u32 depth = 0;
    do {
      if (kind(ahead) == open) ++depth;
      else if (kind(ahead) == close) --depth;
      ++ahead;
    } while (depth > 0 && i_ + ahead < end_);
    return ahead;
  }

  // The token index `ahead` moves to past any attributes that start there.
  u32 past_attributes(u32 ahead) const {
    for (;;) {
      bool std_attr = kind(ahead) == Tk::l_square && kind(ahead + 1) == Tk::l_square;
      bool gnu = kind(ahead) == Tk::identifier && r_->name(tok(ahead)) == "__attribute__" && kind(ahead + 1) == Tk::l_paren;
      if (!std_attr && !gnu) return ahead;
      ahead = past_attribute_specifier(ahead + (gnu ? 1 : 0));
    }
  }

  // Recognized attributes keep the normal grammar even when a peer recovers from a
  // malformed argument on an unknown attribute. Vendor namespaces can add new spellings.
  static bool known_attribute(std::string_view scope, std::string_view name) {
    if (!scope.empty()) return scope == "gnu" || scope == "__gnu__" || scope == "clang" || scope == "__clang__" ||
                               scope == "gsl" || scope == "msvc" || scope == "arm";
    constexpr std::string_view names[] = {"assume", "carries_dependency", "deprecated", "fallthrough", "indeterminate",
        "likely", "maybe_unused", "nodiscard", "noreturn", "no_unique_address", "unlikely"};
    if (name.starts_with("__") && name.ends_with("__") && name.size() > 4) name = name.substr(2, name.size() - 4);
    return std::ranges::contains(names, name);
  }

  std::optional<u32> attribute_argument_end(u32 open, u32 limit, ast::Compatibility mode) const {
    std::vector<Tk> closing{Tk::r_paren};
    std::vector<Tk> skipped;
    for (u32 at = open + 1; at < limit; ++at) {
      const Tk token = kind(at);
      if (const Tk close = items::attribute_closer(token); close != Tk::eof) {
        closing.push_back(close);
        continue;
      }
      if (token != Tk::r_square && token != Tk::r_paren && token != Tk::r_brace && token != Tk::r_splice) continue;
      const auto found = std::find(closing.rbegin(), closing.rend(), token);
      if (found == closing.rend()) {
        if (mode != ast::Compatibility::clang || (token != Tk::r_brace && token != Tk::r_square) ||
            std::ranges::contains(skipped, token)) return std::nullopt;
        continue;
      }
      const auto matched = std::prev(found.base());
      if (mode == ast::Compatibility::gcc) {
        closing.erase(matched);  // GCC balances each kind separately.
      } else if (mode == ast::Compatibility::clang) {
        skipped.insert(skipped.end(), std::next(matched), closing.end());
        closing.erase(matched, closing.end());
      } else {
        if (matched != std::prev(closing.end())) return std::nullopt;
        closing.pop_back();
      }
      if (closing.empty()) return at + 1;
    }
    if (mode == ast::Compatibility::clang) return limit;
    return std::nullopt;
  }

  bool compiler_attribute_balanced(u32 first, u32 after, ast::Compatibility mode) const {
    if (after < first + 4 || kind(after - 2) != Tk::r_square || kind(after - 1) != Tk::r_square) return false;
    const u32 limit = after - 2;
    for (u32 at = first + 2; at < limit;) {
      if (kind(at) == Tk::comma) { ++at; continue; }
      if (kind(at) != Tk::identifier) return false;
      std::string_view scope;
      if (kind(at + 1) == Tk::coloncolon && kind(at + 2) == Tk::identifier) {
        scope = r_->name(tok(at));
        at += 2;
      }
      const auto name = r_->name(tok(at++));
      if (kind(at) == Tk::l_paren) {
        const auto end = attribute_argument_end(at, limit, known_attribute(scope, name) ? ast::Compatibility::spec : mode);
        if (!end) return false;
        at = *end;
      }
      if (at != limit && kind(at) != Tk::comma) return false;
    }
    return true;
  }

  // [dcl.attr.grammar]: each attribute argument must have balanced tokens.
  bool balanced_attributes() {
    const u32 count = past_attributes(0);
    const auto mode = s_->compatibility();
    std::vector<Tk> closing;
    for (u32 offset = 0; offset < count; ++offset) {
      if (mode != ast::Compatibility::spec && closing.empty() && kind(offset) == Tk::l_square &&
          kind(offset + 1) == Tk::l_square) {
        const u32 end = past_attribute_specifier(offset);
        if (compiler_attribute_balanced(offset, end, mode)) {
          offset = end - 1;
          continue;
        }
      }
      switch (Tk token = kind(offset)) {
      case Tk::l_square: closing.push_back(Tk::r_square); break;
      case Tk::l_paren: closing.push_back(Tk::r_paren); break;
      case Tk::l_brace: closing.push_back(Tk::r_brace); break;
      case Tk::l_splice: closing.push_back(Tk::r_splice); break;
      case Tk::r_square:
      case Tk::r_paren:
      case Tk::r_brace:
      case Tk::r_splice:
        // Clang skips an unmatched splice opener in an ordinary attribute argument.
        if (mode == ast::Compatibility::clang && token == Tk::r_paren)
          while (!closing.empty() && closing.back() == Tk::r_splice) closing.pop_back();
        if (closing.empty()) {
          s_->diag(pos() + offset, Diag::unexpected_token, token);
          return false;
        }
        if (token != closing.back()) {
          s_->diag(pos() + offset, Diag::expected_token, closing.back());
          return false;
        }
        closing.pop_back();
        break;
      default: break;
      }
    }
    if (!closing.empty()) {
      s_->diag(pos() + count - 1, Diag::expected_token, closing.back());
      return false;
    }
    return true;
  }
  // [over.oper.general]/1: the punctuators an operator function may be named by.
  static bool overloadable(Tk k) {
    switch (k) {
    case Tk::l_brace: case Tk::r_brace: case Tk::l_paren: case Tk::r_paren: case Tk::l_square: case Tk::r_square:
    case Tk::semi: case Tk::colon: case Tk::coloncolon: case Tk::period: case Tk::question: case Tk::ellipsis:
    case Tk::hash: case Tk::hashhash: case Tk::periodstar:
      return false;
    default: return true;
    }
  }
  std::string_view paired_operator_suffix(u32 ahead = 0) const {
    if (kind(ahead) == Tk::l_paren && kind(ahead + 1) == Tk::r_paren) return "()";
    if (kind(ahead) == Tk::l_square && kind(ahead + 1) == Tk::r_square) return "[]";
    return {};
  }
  std::string_view operator_id_suffix(u32 ahead) const {
    if (auto pair = paired_operator_suffix(ahead); !pair.empty()) return pair;
    Tk k = kind(ahead);
    if (k == Tk::kw_co_await) return " co_await";
    return lex::is_punctuator(k) && overloadable(k) ? lex::spelling(k) : std::string_view{};
  }
  // A name in an id-expression, including ordinary and allocation operator-function-ids.
  std::optional<NameId> expression_id(std::string_view operator_suffix) {
    if (allocation_operator_ahead()) {
      bump();  // operator
      return s_->ins().names.intern(allocation_operator_name());
    }
    if (operator_suffix.empty()) return lookup_id();
    bump();  // operator
    bump();
    if (operator_suffix == "()" || operator_suffix == "[]") bump();
    std::string name = "operator";
    name += operator_suffix;
    return s_->ins().names.intern(name);
  }
  // A GNU asm label after a declarator, `asm("…")`, `__asm("…")` or `__asm__("…")`: the
  // string, the symbol's name as the assembler sees it.
  std::string asm_label(bool& ok) {
    // `__asm` and `__asm__` are lexed as `asm` (lex::keyword).
    if (!is(Tk::kw_asm) || kind(1) != Tk::l_paren) return {};
    bump();
    bump();
    std::string label;
    if (!is(Tk::string_lit) || literal().encoding != lex::Encoding::ordinary) {  // an ordinary string literal
      s_->diag(pos(), Diag::asm_label_string);
      ok = false;
      return {};
    }
    for (u32 u : literal().units) label.push_back(static_cast<char>(u));
    bump();
    while (is(Tk::string_lit) && tok().has(lex::tok_flag::continued)) bump();  // phase 5 joined them
    ok = expect(Tk::r_paren) && ok;
    return label;
  }
  std::string_view name_spelling() const { return r_->name(tok()); }

  // [expr.prim.lambda.general]/3: attributes at the end of an ambiguous requires-clause
  // belong to the lambda. Attributes followed by more of the conversion type stay in it.
  bool lambda_front_attributes_ahead() {
    if (!is(Tk::l_square) || kind(1) != Tk::l_square) return false;
    const u32 after = past_attributes(0);
    switch (kind(after)) {
    case Tk::star: case Tk::amp: case Tk::ampamp: case Tk::kw_const: case Tk::kw_volatile:
    case Tk::kw___restrict: case Tk::kw___restrict__: return false;
    default: return !member_pointer_star(after);
    }
  }

  // Shared by a declarator and the ptr-operators of an unparenthesized new-type-id.
  void pointer_operators(Level& l, bool& ok, bool before_lambda_front_attributes = false) {
    for (;;) {
      u32 at = pos();
      Tk op = kind();
      std::optional<QualType> owner;
      if (auto star = member_pointer_star(0)) {
        u32 next = 0;
        auto scope = nested_name(0, next, /*member_pointer=*/true, substituting_partial_arguments);
        if (scope && next == *star && scope->type && s_->types().valid_member_owner(*scope->type)) {
          owner = scope->type;
        } else {
          s_->diag(at, Diag::member_pointer_owner);
          ok = false;
        }
        for (u32 j = 0; j < *star; ++j) bump();
        op = Tk::star;
      } else if (op != Tk::star && op != Tk::amp && op != Tk::ampamp) {
        break;
      }
      bump();
      // Pointer attributes appertain to the pointer type ([dcl.ptr], [dcl.mptr]).
      if (op == Tk::star && !(before_lambda_front_attributes && lambda_front_attributes_ahead()))
        skip_attributes(nullptr, attr_std | attr_gnu, nullptr, /*annotation_type_context=*/true);
      int cv = 0;
      std::optional<u32> restrict_at;
      while (op == Tk::star) {
        if (is(Tk::kw_const) || is(Tk::kw_volatile)) {
          int bit = is(Tk::kw_const) ? 1 : 2;
          if (cv & bit) {
            s_->diag(pos(), Diag::duplicate_specifier, kind());
            ok = false;
          }
          cv |= bit;
        } else if (is(Tk::kw___restrict) || is(Tk::kw___restrict__)) {
          if (restrict_at) {
            s_->diag(pos(), Diag::duplicate_specifier, kind());
            ok = false;
          } else {
            restrict_at = pos();
          }
        } else break;
        bump();
      }
      l.pointers.push_back({op, sema::Cv(cv), at, owner, restrict_at});
    }
  }

  bool allocation_operator_ahead(u32 ahead = 0) const {
    return kind(ahead) == Tk::kw_operator && (kind(ahead + 1) == Tk::kw_new || kind(ahead + 1) == Tk::kw_delete);
  }

  bool conversion_id_ahead(u32 ahead = 0) const {
    Tk next = kind(ahead + 1);
    return kind(ahead) == Tk::kw_operator &&
           (starts_decl_specifier(next) || next == Tk::identifier || next == Tk::coloncolon);
  }

  // [class.conv.fct]: a type-specifier-seq followed by its ptr-operators. The
  // conversion function's own parameter list is outside the conversion-type-id.
  std::optional<QualType> conversion_type_id(bool before_lambda_front_attributes = false) {
    DeclSpec spec = decl_specifiers(/*in_type_id=*/true, /*friend_at=*/nullptr, /*allow_conversion_id=*/false,
                                   /*class_member=*/false, /*allow_constrained_auto=*/false,
                                   before_lambda_front_attributes);
    if (!spec.ok) return std::nullopt;
    if (spec.is_static || spec.is_extern || spec.is_inline || spec.is_constexpr || spec.is_consteval ||
        spec.is_constinit || spec.is_typedef) {
      s_->diag(spec.begin, Diag::expected_type_specifier);
      return std::nullopt;
    }
    Level target;
    Declarator d;
    d.begin = spec.begin;
    pointer_operators(target, d.ok, before_lambda_front_attributes);
    const Suffix* fn = nullptr;
    QualType type = build(target, spec.type, fn, d, true);
    if (!d.ok) return std::nullopt;
    if (s_->types().has_placeholder(type)) {
      s_->diag(spec.begin, Diag::not_supported, Tk::kw_auto);
      return std::nullopt;
    }
    return type;
  }

  // An operator-function-id ([over.oper.general]) at `operator`: `operator@`, named as the
  // splitter spells it; none, diagnosed, for an operator ycxx does not name yet.
  std::optional<NameId> operator_function_name() {
    if (auto suffix = operator_id_suffix(1); !suffix.empty()) return expression_id(suffix);
    bump();
    if (is(Tk::kw_new) || is(Tk::kw_delete)) return s_->ins().names.intern(allocation_operator_name());
    s_->diag(pos(), Diag::not_supported, Tk::kw_operator);
    return std::nullopt;
  }

  // The allocation operator's keyword and optional empty brackets follow `operator`.
  std::string_view allocation_operator_name() {
    const auto f = is(Tk::kw_new) ? sema::AllocationFunction::allocate : sema::AllocationFunction::deallocate;
    bump();
    const bool array = is(Tk::l_square) && kind(1) == Tk::r_square;
    if (array) {
      bump();
      bump();
    }
    return sema::allocation_name(f, array);
  }

  // From this array suffix to the declarator-id, other array dimensions and parentheses
  // preserve a direct array member. A pointer or function constructor in between does not.
  static bool names_array_member(const Level& level) {
    for (const Level* part = &level; part; part = part->inner.get()) {
      if ((part != &level && !part->pointers.empty()) || std::ranges::any_of(part->suffixes, &Suffix::function))
        return false;
      if (part->named) return true;
    }
    return false;
  }

  Level level(bool abstract, bool& ok, bool conversion = false, bool defer_exception = false,
              MemberArrayBounds member_array_bounds = MemberArrayBounds::none) {
    Level l;
    pointer_operators(l, ok);
    // A parameter pack's declarator ([dcl.fct]/23, [temp.param]/17): `T... x`, `Ts&&...`.
    if (abstract && packs_in_declarators_ && is(Tk::ellipsis)) {
      bump();
      l.pack = true;
    }
    if (!abstract && qualified_ahead()) {
      // A qualified declarator-id `N::C::name`, defining a member of namespace N or class C
      // ([namespace.memdef], [class.mfct], [class.static.data]). What follows it is looked up in
      // that scope.
      u32 next = 0;
      l.qualifier_at = pos();
      bool alias_failed = false;
      auto sc = [&] {
        const sema::Sema::DeclaratorQualifierScope reading{*s_};
        return committed_nested_name(0, next, &alias_failed);
      }();
      if (!sc) {
        if (!alias_failed)
          s_->diag(pos(), Diag::not_a_namespace, is(Tk::identifier) ? name_of(tok()) : s_->no_name());
        ok = false;
        return l;
      }
      l.qualified = true;
      l.qualifier = next >= 2 && kind(next - 2) == Tk::identifier ? name_of(tok(next - 2)) : s_->no_name();
      l.scope = *sc;
      for (u32 j = 0; j < next; ++j) bump();
      if (qualified_hook) qualified_hook(*sc);
    }
    if (conversion) {
      l.name_at = pos();
      bump();  // operator
      l.conversion_target = conversion_type_id();
      ok = l.conversion_target.has_value() && ok;
      if (!ok) return l;
      l.name = s_->ins().names.intern(lex::conversion_function_name);
      l.named = true;
    } else if (!abstract && literal_operator_ahead()) {
      l.name_at = pos();
      auto n = lookup_id();
      if (!n) {
        ok = false;
        return l;
      }
      l.name = *n;
      l.named = true;
    } else if (!abstract && is(Tk::kw_operator)) {
      // An operator-function-id ([over.oper.general]): `operator@`, named as the splitter spells it.
      l.name_at = pos();
      auto n = operator_function_name();
      if (!n) {
        ok = false;
        return l;
      }
      l.name = *n;
      l.named = true;
    } else if (is(Tk::identifier)) {
      l.name = name_of(tok());
      l.named = true;
      l.name_at = pos();
      bump();
      // A template-id: the declarator of an explicit specialization ([temp.expl.spec]).
      if (!abstract && is(Tk::less) && template_ids_in_declarators && s_->is_template_name(l.name)) {
        l.template_args_at = pos();
        l.template_args = template_argument_list(&l.replay_template_args_at);
        if (!l.template_args) ok = false;
      }
    } else if (is(Tk::l_paren) &&
               (kind(1) == Tk::star || kind(1) == Tk::amp || kind(1) == Tk::ampamp || kind(1) == Tk::l_paren ||
                (kind(1) == Tk::identifier && (!abstract || !params_ahead())) || member_pointer_star(1))) {
      // In an abstract declarator, a type-name after `(` begins a parameter declaration
      // instead of naming the entity declared ([dcl.ambig.res]).
      bump();
      l.inner = std::make_unique<Level>(level(abstract, ok, /*conversion=*/false, /*defer_exception=*/false,
                                             member_array_bounds));
      ok = expect(Tk::r_paren) && ok;
    } else if (!abstract) {
      s_->diag(pos(), Diag::expected_unqualified_id);
      ok = false;
    }
    if (l.named)  // appertains to the declarator-id ([dcl.meaning.general]/1)
      skip_attributes(&l.attributes, attr_std | attr_gnu, &l.annotations);
    for (;;) {
      if (is(Tk::l_paren) && !abstract && in_params_ == 0 && !params_ahead()) break;  // `T x(args)`: an initializer
      if (is(Tk::l_paren)) {
        bump();
        l.suffixes.push_back(parameters(ok));
        // A member function's cv-qualifier-seq ([dcl.fct]).
        int cv = 0;
        while (is(Tk::kw_const) || is(Tk::kw_volatile)) {
          cv |= is(Tk::kw_const) ? 1 : 2;
          bump();
        }
        Suffix& suffix = l.suffixes.back();
        suffix.cv = sema::Cv(cv);
        suffix.ref_at = pos();
        if (accept(Tk::amp)) suffix.ref = ast::RefQual::lvalue;
        else if (accept(Tk::ampamp)) suffix.ref = ast::RefQual::rvalue;
        // Parameter scope includes the exception specification and trailing return type
        // ([basic.scope.param]). Bind the adjusted types from the parameter list.
        if (is(Tk::kw_noexcept) || is(Tk::arrow)) {
          s_->push_scope();
          // In a template's trailing return type, a dependent `decltype` operand is kept as
          // written for the specialization's symbol, its parameters by position (#1884).
          std::map<u32, ast::VDepFnParam> written_parameters;
          std::map<NameId, ast::VDepFnParam> written_packs;
          for (std::size_t i = 0; i < suffix.params.size(); ++i) {
            const Param& p = suffix.params[i];
            if (p.name == s_->no_name()) continue;
            const auto local = s_->declare_local(p.name, p.type, sema::local_flag::parameter, p.at, false);
            // A function parameter pack is written as a parameter; its expansion `a...` is
            // `sp fp_` ([temp.variadic]/5, Itanium C++ ABI §5.1.6; #1115).
            written_parameters.emplace(local, ast::VDepFnParam{0, u16(i), u8(ast::cv_of(p.type))});
            if (s_->types().kind(p.type) == sema::TypeKind::pack_expansion)
              written_packs.emplace(p.name, ast::VDepFnParam{0, u16(i), u8(ast::cv_of(p.type))});
          }
          // A qualified name redeclares a function whose own declaration has the specification
          // replayed; its condition is compared with that declaration's (`define_member`).
          suffix.deferred_exception = defer_exception && l.named && !l.qualified && l.suffixes.size() == 1;
          exception_specifier(suffix, ok, suffix.deferred_exception);
          const bool has_trailing = accept(Tk::arrow);
          if (has_trailing) {
            TypeAliasCheckScope aliases{*this, l.named && s_->templated(), /*type_default=*/false};
            const u32 trailing_begin = index();
            // A member template of a class specialization is still a template definition: its
            // own head is unbound (#1893).
            const bool written = l.named && s_->templated() && (!s_->instantiating() || s_->in_template_definition());
            auto saved_parameters = std::exchange(written_function_parameters_,
                                                  written ? std::move(written_parameters) : std::map<u32, ast::VDepFnParam>{});
            auto saved_packs = std::exchange(written_function_packs_,
                                             written ? std::move(written_packs) : std::map<NameId, ast::VDepFnParam>{});
            const bool saved_writing = std::exchange(writing_trailing_return_, written);
            const auto object = l.named && in_params_ == 0 ? declarator_object(l, suffix) : std::nullopt;
            const auto saved_this = object ? std::exchange(s_->this_type, object) : s_->this_type;
            const bool no_object = l.named && in_params_ == 0 && (static_member_declarator || suffix.explicit_object_at);
            const bool saved_forbidden = std::exchange(s_->implicit_object_forbidden, s_->implicit_object_forbidden || no_object);
            const u32 lambdas = lambdas_parsed_;
            suffix.trailing = trailing_return_type();
            suffix.trailing_has_lambda = lambdas_parsed_ != lambdas;
            s_->implicit_object_forbidden = saved_forbidden;
            s_->this_type = saved_this;
            writing_trailing_return_ = saved_writing;
            written_function_parameters_ = std::move(saved_parameters);
            written_function_packs_ = std::move(saved_packs);
            suffix.trailing_tokens = std::pair(trailing_begin, index());
            if (suffix.trailing)
              suffix.trailing = retain_type_alias_checks(*suffix.trailing, aliases.checks, aliases.type_default);
          }
          s_->pop_scope();
          if (has_trailing && !suffix.trailing) {
            ok = false;
            return l;
          }
        }
        // Dynamic exception specifications and repeated qualifiers are unsupported.
        if (is(Tk::amp) || is(Tk::ampamp) || is(Tk::kw_noexcept) || is(Tk::kw_throw) || is(Tk::arrow)) {
          unsupported(pos());
          ok = false;
          return l;
        }
      } else if (is(Tk::l_square)) {
        u32 at = pos();
        bump();
        if (is(Tk::l_square)) {
          s_->diag(at, Diag::not_supported, Tk::l_square);  // an attribute-specifier
          ok = false;
          return l;
        }
        if (is(Tk::r_square)) {
          bump();
          Suffix s;
          s.unknown_bound = true;
          l.suffixes.push_back(std::move(s));
          continue;
        }
        Suffix s;
        // [dcl.array]: retain a direct member's dependent sizeof(type-id) until the
        // class specialization replays its member declaration with the arguments bound.
        const bool array_member = member_array_bounds != MemberArrayBounds::none && names_array_member(l);
        const auto replay = array_member && member_array_bounds == MemberArrayBounds::nested_layout
            ? TemplateArgumentReplay::member_array_bound : TemplateArgumentReplay::none;
        const TemplateArgumentReplayScope bound(*this, replay);
        const auto saved_layout = layout_argument_at_;
        if (array_member) {
          u32 offset = 0;
          while (kind(offset) == Tk::l_paren) ++offset;
          if (kind(offset) == Tk::kw_sizeof) layout_argument_at_ = pos() + offset;
        }
        // Any other bound in a declaration keeps its value-dependent operators, layout queries
        // and qualified names as `VDep*` values, as a template argument does: they are part of
        // the declared type ([temp.dep.constexpr], [temp.over.link]/5, #1191).
        const auto saved_value_argument = in_template_value_argument_;
        if (!array_member) in_template_value_argument_ = s_->unevaluated;
        Ex e = s_->promote(constant_expression());
        in_template_value_argument_ = saved_value_argument;
        layout_argument_at_ = saved_layout;
        sema::Evaluated ev = sema::Evaluator(*s_, questions()).evaluate(e);
        auto v = ev.value;
        if (ev.dependent) {
          // A member array's specialization replays the declaration with its arguments bound and
          // evaluates the bound there ([temp.inst]/3), so the pattern keeps any value-dependent
          // bound: a member constant, `sizeof...`, a conditional, arithmetic ([temp.dep.constexpr]).
          const bool saved_bound = std::exchange(replayed_member_array_bound_, array_member);
          const bool saved_array_bound = std::exchange(reading_array_bound_, !array_member);
          s.dependent_bound = template_value(e, s_->types().canonical(e.type()));
          reading_array_bound_ = saved_array_bound;
          replayed_member_array_bound_ = saved_bound;
          ok = expect(Tk::r_square) && ok && s.dependent_bound.has_value();
          l.suffixes.push_back(std::move(s));
          continue;
        }
        bool bad_bound = !v || s_->world().values.rec(*v).kind != sema::ValueKind::integer || s_->world().values.rec(*v).wide;
        if (!bad_bound) {
          const auto rec = s_->world().values.rec(*v);
          const auto builtin = s_->types().builtin_of(rec.type);
          const bool neg = builtin && ast::is_signed(s_->world().target, *builtin) &&
                           ast::is_negative(ast::int_bits(s_->ins(), *v));
          bad_bound = neg || rec.bits == 0;
        }
        if (bad_bound) {
          if (e.ok()) s_->diag(at + 1, Diag::bound_not_constant);
          ok = false;
        } else {
          s.bound = s_->world().values.rec(*v).bits;
        }
        ok = expect(Tk::r_square) && ok;
        l.suffixes.push_back(std::move(s));
      } else {
        break;
      }
    }
    return l;
  }

  struct TypeQualifier {
    sema::Sema::Scope scope;
    NameId name;
    u32 at;
  };

  enum class QualifierLookup { ordinary, type, elaborated_enum, namespace_specifier };

  // A nested-name-specifier ([expr.prim.id.qual]) at token `start` ahead: `::`, `N::`, `N::C::`,
  // resolved as it is read, without consuming it. `next` is where the name after it is.
  std::optional<sema::Sema::Scope> nested_name(u32 start, u32& next, bool member_pointer = false,
                                               bool checked = false, QualifierLookup lookup = QualifierLookup::ordinary,
                                               bool check_injected_access = false,
                                               std::vector<TypeQualifier>* type_qualifiers = nullptr,
                                               bool* failed_qualifier = nullptr,
                                               std::optional<u32>* committed_failure = nullptr,
                                               std::optional<u32>* ambiguous_namespace = nullptr,
                                               bool committed_type = false,
                                               std::optional<u32>* ambiguous_module_namespace = nullptr) {
    u32 j = start;
    const auto alias_failures = alias_constraint_failures_;
    std::optional<sema::Sema::Scope> s;
    if (kind(j) == Tk::kw_decltype && kind(j + 1) == Tk::l_paren) {
      // A lookahead's diagnostics are the committed reading's to give.
      const bool selected = checked || check_injected_access || member_pointer || committed_failure || committed_type;
      u32 saved = i_;
      const bool saved_half = half_;
      const std::size_t diags = s_->diag_count();
      i_ += j;
      auto t = decltype_expression_type();
      bool closed = is(Tk::coloncolon);
      j = i_ - saved + 1;
      i_ = saved;
      half_ = saved_half;
      if (!selected) s_->truncate_diags(diags);
      if (!t || !closed) {
        if (failed_qualifier) *failed_qualifier = true;
        return std::nullopt;
      }
      s = sema::Sema::Scope{std::nullopt, *t};
    } else if (kind(j) == Tk::coloncolon) {
      s = sema::Sema::global_scope();
      ++j;
    } else if (kind(j) == Tk::identifier && kind(j + 1) == Tk::coloncolon) {
      const std::optional<u32> at = (lookup == QualifierLookup::elaborated_enum || check_injected_access)
                                        ? std::optional{pos() + j}
                                        : std::nullopt;
      bool ambiguous = false;
      s = s_->scope_named(name_of(tok(j)), at,
                          (ambiguous_namespace || ambiguous_module_namespace) ? &ambiguous : nullptr,
                          lookup != QualifierLookup::namespace_specifier);
      if (!s) return std::nullopt;
      if (ambiguous && ambiguous_namespace) *ambiguous_namespace = j;
      if (ambiguous && ambiguous_module_namespace && s_->is_module_namespace_branch(*s))
        *ambiguous_module_namespace = j;
      j += 2;
    } else if (auto t = template_id_scope(std::nullopt, j, /*scope=*/true, checked || check_injected_access,
                                          failed_qualifier, committed_failure, /*conversion=*/false,
                                          committed_type || member_pointer)) {
      s = t;
    } else {
      return std::nullopt;
    }
    for (;;) {
      if (kind(j) == Tk::identifier && kind(j + 1) == Tk::coloncolon) {
        NameId n = name_of(tok(j));
        if (lookup == QualifierLookup::elaborated_enum) {
          s = s_->qualified_enum_scope(*s, n, pos() + j);
          if (!s) return std::nullopt;
          j += 2;
          continue;
        }
        if (lookup == QualifierLookup::type || lookup == QualifierLookup::ordinary) {
          std::optional<u32> at = check_injected_access ? std::optional{pos() + j} : std::nullopt;
          auto injected = s_->qualified_injected_type(*s, n, at, /*type_only=*/true);
          if (injected.type) {
            s = sema::Sema::Scope{std::nullopt, *injected.type};
            j += 2;
            continue;
          }
        }
        bool ambiguous = false;
        const bool record_ambiguity = (ambiguous_namespace && !*ambiguous_namespace) ||
                                      (ambiguous_module_namespace && !*ambiguous_module_namespace);
        auto m = s_->scope_member(*s, n, /*assume_dependent_type=*/true, record_ambiguity ? &ambiguous : nullptr);
        if (!m) return std::nullopt;
        if (ambiguous && ambiguous_namespace && !*ambiguous_namespace) *ambiguous_namespace = j;
        if (ambiguous && ambiguous_module_namespace && !*ambiguous_module_namespace && s_->is_module_namespace_branch(*m))
          *ambiguous_module_namespace = j;
        if (member_pointer || checked) check_type_access(*s, n, pos() + j);
        else if (type_qualifiers && s->type) type_qualifiers->push_back({*s, n, pos() + j});
        s = m;
        j += 2;
      } else if (auto t = template_id_scope(s, j, /*scope=*/true, checked || check_injected_access,
                                            failed_qualifier, committed_failure, /*conversion=*/false,
                                            committed_type || member_pointer)) {
        s = t;
      } else {
        if (alias_constraint_failures_ != alias_failures) return std::nullopt;
        break;
      }
    }
    if (member_pointer && kind(j) == Tk::star) {
      next = j;
      return s;
    }
    // `S::template f`: the name after the keyword ([temp.names]/3); `next` stays at the keyword.
    if (kind(j) == Tk::kw_template && kind(j + 1) == Tk::identifier) {
      next = j;
      return s;
    }
    if (kind(j) != Tk::identifier && kind(j) != Tk::tilde && kind(j) != Tk::kw_operator) return std::nullopt;
    next = j;
    return s;
  }
  // A selected nested name checks alias constraints and module namespace ambiguity.
  // Its caller still handles access.
  std::optional<sema::Sema::Scope> committed_nested_name(u32 start, u32& next, bool* diagnosed = nullptr) {
    const auto before = alias_constraint_failures_;
    std::optional<u32> ambiguous_module_namespace;
    auto scope = nested_name(start, next, /*member_pointer=*/false, /*checked=*/false, QualifierLookup::ordinary,
                             /*check_injected_access=*/false, nullptr, nullptr, nullptr, nullptr,
                             /*committed_type=*/true, &ambiguous_module_namespace);
    if (diagnosed) *diagnosed = alias_constraint_failures_ != before || ambiguous_module_namespace.has_value();
    if (ambiguous_module_namespace) {
      const u32 at = *ambiguous_module_namespace;
      s_->diag(pos() + at, Diag::ambiguous_name, name_of(tok(at)));
      return std::nullopt;
    }
    return scope;
  }
  // A component `X<args>::` at `j` ahead naming a class template specialization, found by
  // unqualified lookup or in namespace `in` ([temp.names]); `j` moves past the `::`. The arguments
  // are parsed ahead of the tokens being taken. A speculative lookup discards its diagnostics.
  // A chosen expression retains a constraint failure within a complete argument list and records
  // where to resume after its `::`.
  std::optional<sema::Sema::Scope> template_id_scope(std::optional<sema::Sema::Scope> in, u32& j, bool scope = true,
                                                     bool checked = false, bool* failed_qualifier = nullptr,
                                                     std::optional<u32>* committed_failure = nullptr,
                                                     bool conversion = false, bool committed_type = false,
                                                     bool classify_only = false, bool implicit_template = false) {
    // `Q::template M<args>` ([temp.names]/4): the keyword says M names a template.
    const bool keyword = in && kind(j) == Tk::kw_template;
    const u32 k = keyword ? j + 1 : j;
    if (kind(k) != Tk::identifier || kind(k + 1) != Tk::less) return std::nullopt;
    NameId n = name_of(tok(k));
    const ast::TemplateParamSema* tt = in ? nullptr : s_->template_template_param(n);
    std::optional<ast::DeclSema> tmpl;
    bool dependent_member = false;
    if (in && in->ns) {
      tmpl = conversion ? s_->namespace_expression_type_template(*in->ns, n, pos() + k)
                        : s_->namespace_type_template(*in->ns, n);
    } else if (in) {
      // A class's member alias template ([temp.mem]); a dependent class's, once it is known.
      tmpl = s_->member_template_scope(*in, n, keyword || implicit_template, dependent_member);
    } else if (!tt) {
      const std::size_t diags = s_->diag_count();
      tmpl = s_->type_template(n, checked ? std::optional{pos() + k} : std::nullopt);
      if (checked && s_->has_error_since(diags)) return std::nullopt;
    }
    bool builtin = !in && !tt && !tmpl && s_->builtin_template(n);  // `__make_integer_seq<…>::`
    if (!tmpl && !tt && !builtin && !dependent_member) return std::nullopt;
    const bool namespace_template = tmpl && (!in || in->ns) && s_->namespace_scoped(tmpl->entity);
    const bool ordinary = alias_constraints_enabled_ && !s_->templated();
    TemplateArgumentEnd extent{};
    if (ordinary && namespace_template && (scope || classify_only)) {
      extent = template_argument_end(k + 1, /*verify_openers=*/true);
      if (extent.closed && (extent.half || kind(extent.next) != Tk::coloncolon)) {
        if (scope) return std::nullopt;
        qualified_half_ = extent.half;
        j = extent.next;
        // Classification consumes only the extent. The selected reading will form the type.
        return sema::Sema::Scope{std::nullopt, s_->builtin(Builtin::dependent)};
      }
    }
    u32 saved = i_;
    bool saved_half = half_;
    std::size_t diags = s_->diag_count();
    const auto alias_failures = alias_constraint_failures_;
    const u32 name_at = pos() + k;
    const bool selected = !in_template_id_lookahead_ && (checked || committed_failure || committed_type);
    const bool known_qualifier = scope && extent.closed && !extent.half && kind(extent.next) == Tk::coloncolon;
    i_ += k + 1;
    bool took_closer = false;
    const u32 ranks = deferred_rank_checks_;
    const u32 qualified_types = deferred_qualified_type_arguments_;
    std::vector<sema::WrittenTemplateArgument> written;
    auto args = [&] {
      const TemplateIdLookahead lookahead{*this, !selected};
      return template_argument_list(nullptr, &took_closer, /*expand_empty=*/false, nullptr,
                                    /*retain_decltype=*/false, selected ? &written : nullptr);
    }();
    u32 after = i_ - saved;
    const bool followed_by_scope = !half_ && kind() == Tk::coloncolon;
    // The draft's omitted disambiguator applies only to the terminal name.
    const bool implicit_qualifier = implicit_template && dependent_member && !keyword && followed_by_scope &&
                                    s_->compatibility() == ast::Compatibility::spec;
    const bool closed = took_closer && (scope ? followed_by_scope : !implicit_qualifier);
    bool ended_half = half_;  // the list ended in the first half of a `>>`
    const bool constrained_alias = tmpl && tmpl->kind == ast::DeclKind::type_alias && tmpl->constraints != sema::ConstId::none;
    std::optional<QualType> t;
    if (args && closed) {
      // A terminal namespace alias already names a type in lookahead. Its expansion may
      // instantiate another template, so leave substitution to the committed parse.
      if (classify_only && in && in->ns && constrained_alias && (half_ || kind() != Tk::coloncolon))
        t = s_->builtin(Builtin::dependent);
      else
        t = tt ? s_->template_param_id(*tt, *args, name_at, pos(), written)
            : builtin ? s_->builtin_template_id(n, *args, 0)
            : dependent_member ? std::optional(s_->dependent_member_template_id(*in->type, n, *args))
                               : type_template_id(*tmpl, *args, name_at, deferred_rank_checks_ != ranks,
                                                  deferred_qualified_type_arguments_ != qualified_types, written);
    }
    i_ = saved;
    half_ = saved_half;
    if (!scope) qualified_half_ = ended_half;
    const bool alias_failed = alias_constraint_failures_ != alias_failures;
    if (alias_failed && failed_qualifier) *failed_qualifier = true;
    if (alias_failed && selected && committed_failure && scope && (known_qualifier || closed))
      *committed_failure = (known_qualifier ? extent.next : after) + 1;
    const bool probe_failure = args && failed_qualifier && (scope || constrained_alias);
    const bool commit_argument_failure = scope && !args && committed_failure;
    if (!t && closed && (probe_failure || commit_argument_failure)) {
      const bool unsatisfied = std::ranges::any_of(std::span(s_->diagnostics()).subspan(diags), [](const auto& d) {
        return sema::sema_diag_of(d.id) == Diag::constraints_not_satisfied;
      });
      if (probe_failure) *failed_qualifier |= unsatisfied || constrained_alias;
      if (commit_argument_failure && unsatisfied) *committed_failure = after + 1;
    }
    if (t && checked && tmpl) {
      if (!in) s_->unqualified_type_template_access(*tmpl, n, name_at);
      else if (in->type) s_->member_template_access(*in->type, tmpl->entity, n, name_at);
    }
    if (!checked && !(selected && alias_failed) && (!committed_failure || !*committed_failure)) s_->truncate_diags(diags);
    if (!t) return std::nullopt;
    j = scope ? after + 1 : after;
    return sema::Sema::Scope{std::nullopt, *t};
  }

  // Whether the qualified type name `qualified_type` read last ended in the first half of a `>>`:
  // the tokens it takes then stop at that `>>`, whose second half its taker keeps.
  bool qualified_half_ = false;
  // Takes the `n` tokens of a qualified type name `qualified_type` read.
  void take_qualified(u32 n) {
    bool half = qualified_half_;
    for (u32 j = 0; j < n; ++j) bump();
    if (half) half_ = true;
  }

  // A qualified type name at token `start`: its type and the tokens it takes.
  // `checked`: the name is taken here, so its access is checked ([class.access]/4).
  // `dependent_member`: whether the name is a member of a dependent class, which in a block names a
  // type only after `typename` ([temp.res.general]/4-5). A namespace's alias template whose target
  // is a dependent member type is not one ([temp.alias]).
  std::optional<std::pair<QualType, u32>> qualified_type(u32 start, bool checked = false, bool type_only = false,
                                                       bool* failed_qualifier = nullptr,
                                                       bool* terminal_template_id = nullptr,
                                                       bool template_argument = false,
                                                       bool conversion = false,
                                                       bool* dependent_member = nullptr) {
    const bool classify_only = !checked && alias_constraints_enabled_ && !s_->templated();
    const TemplateIdLookahead lookahead{*this, in_template_id_lookahead_ || !checked};
    u32 next = 0;
    bool check_qualifier = checked && substituting_partial_arguments;
    const auto diags = s_->diag_count();
    const auto alias_failures = alias_constraint_failures_;
    std::optional<u32> ambiguous_namespace;
    auto s = nested_name(start, next, /*member_pointer=*/false, check_qualifier, QualifierLookup::type, checked,
                         nullptr, failed_qualifier, nullptr, conversion ? &ambiguous_namespace : nullptr);
    if (ambiguous_namespace) {
      s_->diag(pos() + *ambiguous_namespace, Diag::ambiguous_name, name_of(tok(*ambiguous_namespace)));
      return std::nullopt;
    }
    if (checked && (s_->has_error_since(diags) || alias_constraint_failures_ != alias_failures)) return std::nullopt;
    if (!s) return std::nullopt;
    if (dependent_member) *dependent_member = s->type && s_->types().is_dependent(*s->type);
    // `C::M<args>`, `C::template M<args>`, `Q::template M<args>`: a member alias template's
    // specialization ([temp.mem], [temp.names]/4).
    if ((s->type || kind(next) == Tk::kw_template) && (kind(next) == Tk::identifier || kind(next) == Tk::kw_template)) {
      u32 j = next;
      qualified_half_ = false;
      const u32 first = index() + start;
      // The terminal name of a typename-specifier is type-only ([temp.names], [temp.res.general]).
      const bool implicit_template = s_->compatibility() != ast::Compatibility::clang && first != 0 &&
                                     r_->tokens[first - 1].kind == Tk::kw_typename;
      if (auto t = template_id_scope(s, j, /*scope=*/false, checked, nullptr, nullptr,
                                     /*conversion=*/false, /*committed_type=*/false, classify_only, implicit_template)) {
        if (terminal_template_id && kind(j) != Tk::coloncolon) *terminal_template_id = true;
        return std::pair{*t->type, j - start};
      }
      if (kind(next) == Tk::kw_template) return std::nullopt;
    }
    if (kind(next) != Tk::identifier || kind(next + 1) == Tk::coloncolon) return std::nullopt;
    // `N::X<args>`: a class template specialization named in a namespace ([temp.names]).
    qualified_half_ = false;
    NameId name = name_of(tok(next));
    if (template_argument && s->ns && kind(next + 1) == Tk::less &&
        s_->namespace_names_call_template(*s->ns, name))
      return std::nullopt;
    if (kind(next + 1) == Tk::less && s->ns) {
      u32 j = next;
      const auto diags = s_->diag_count();
      if (auto t = template_id_scope(s, j, /*scope=*/false, checked, failed_qualifier, nullptr, conversion,
                                     /*committed_type=*/false, classify_only)) {
        if (terminal_template_id && kind(j) != Tk::coloncolon) *terminal_template_id = true;
        return std::pair{*t->type, j - start};
      }
      if (checked && (s_->has_error_since(diags) || alias_constraint_failures_ != alias_failures)) return std::nullopt;
    }
    if (template_argument && next == 2 && s_->scope_names_static_data_member(*s, name))
      return std::nullopt;
    std::optional<u32> at = checked ? std::optional{pos() + next} : std::nullopt;
    if (type_only) {
      if (s->ns) {
        auto t = s_->namespace_elaborated_type(*s->ns, name, at, ast::DeclKind::class_);
        return t ? std::optional{std::pair{*t, next + 1 - start}} : std::nullopt;
      }
      auto t = s_->qualified_elaborated_class(*s, name, at);
      return t ? std::optional{std::pair{*t, next + 1 - start}} : std::nullopt;
    }
    auto injected = s_->qualified_injected_type(*s, name, at, false);
    if (injected.found)
      return injected.type ? std::optional{std::pair{*injected.type, next + 1 - start}} : std::nullopt;
    // A namespace-qualified class template name does not name its injected class ([temp.local]/5).
    // It can serve as a deduced class type where the caller allows one ([dcl.type.class.deduct]).
    if (s->ns && !conversion && kind(next + 1) != Tk::less) {
      if (auto c = s_->namespace_class_template(*s->ns, name)) {
        if (qualified_deduced_ok_) return std::pair{s_->types().deduced_class(c->entity), next + 1 - start};
        if (at) s_->diag(*at, Diag::class_deduction_context, name);
        return std::nullopt;
      }
    }
    auto t = conversion && s->ns && at ? s_->namespace_conversion_type(*s, name, *at)
                                 : s_->scope_type(*s, name);
    if (!t) return std::nullopt;
    if (checked) check_type_access(*s, name, *at);
    return std::pair{*t, next + 1 - start};
  }
  void check_type_access(const sema::Sema::Scope& scope, NameId name, u32 at) {
    if (scope.type && s_->types().is_dependent(*scope.type)) {
      ++deferred_argument_checks_;
      if (in_template_type_argument_ && !in_template_id_lookahead_) ++deferred_qualified_type_arguments_;
    }
    s_->type_member_access(scope, name, at);
  }
  // Called once a qualified declarator-id is read, before its parameters, so they are looked up
  // in the scope it names ([basic.scope.namespace], [class.mfct]).
  std::function<void(const sema::Sema::Scope&)> qualified_hook;
  // In an explicit specialization, a declarator-id may be a template-id ([temp.expl.spec]/1).
  bool template_ids_in_declarators = false;
  // In a parameter-declaration or a template-parameter, an ellipsis may begin a pack's declarator.
  bool packs_in_declarators_ = false;
  // An ordinary default of a consteval function is evaluated with that function's call.
  bool consteval_parameter_defaults = false;
  // The class of a non-static member's declarator in its class's member-specification: `this`
  // names its object in the declarator's trailing return type ([expr.prim.this]/3).
  std::optional<QualType> member_object_class;
  // A static member's declarator in its class's member-specification.
  bool static_member_declarator = false;

  // Whether the `(` here begins a parameter-declaration-clause rather than an initializer
  // ([dcl.ambig.res]: what can be a declaration is one).
  bool params_ahead(u32 open = 0, bool statement = false) {
    const sema::Sema::LookaheadPacks packs{*s_};
    // An explicit object parameter ([dcl.fct]/3): `this` before a decl-specifier, where an
    // expression's `this` is followed by an operator or a delimiter.
    if (kind(open + 1) == Tk::kw_this) {
      const Tk next = kind(open + 2);
      return next == Tk::identifier || next == Tk::coloncolon || next == Tk::kw_typename || simple_type_keyword(next) ||
             starts_decl_specifier(next) || past_attributes(open + 2) != open + 2;
    }
    for (u32 first = open + 1;;) {
      if (past_attributes(first) != first) return true;  // a parameter's attributes ([dcl.fct]/3)
      if (complex_ahead(first) || bitint_ahead(first)) return true;
      const Tk k = kind(first), next = kind(first + 1);
      const auto decltype_end = k == Tk::kw_decltype && next == Tk::l_paren
          ? std::optional{past_parentheses(first + 1)} : std::nullopt;
      const bool unqualified_decltype = decltype_end && kind(*decltype_end) != Tk::coloncolon;
      u32 after_type = first + 1;
      if (constrained_auto_ahead(first)) {
        ++after_type;
      } else if (const auto constrained = constrained_auto_with_arguments_ahead(first)) {
        after_type = first + *constrained;
      } else if (k == Tk::kw_typename && qualified_type_ahead(after_type)) {
        const bool saved_half = qualified_half_;
        auto q = qualified_type(after_type);
        qualified_half_ = saved_half;
        if (!q) return true;  // diagnose a bad typename-specifier in the declaration
        after_type += q->second;
      } else if (unqualified_decltype) {
        after_type = *decltype_end;
      } else if (!simple_type_keyword(k)) {
        const bool computed = decltype_end.has_value();
        if (k == Tk::r_paren || k == Tk::ellipsis || (starts_decl_specifier(k) && !computed)) return true;
        if ((k == Tk::identifier && next == Tk::coloncolon) || k == Tk::coloncolon || computed) {
          bool dependent_member = false;  // `N::S`, `C::E`, `::S`, `decltype(e)::S`
          auto q = qualified_type(first, /*checked=*/false, /*type_only=*/false, nullptr, nullptr,
                                  /*template_argument=*/false, /*conversion=*/false, &dependent_member);
          if (!q) return false;
          // A member of a dependent class is no type without `typename` in a block ([temp.res.general]/5).
          if (s_->in_function_body && dependent_member && s_->types().kind(q->first) == sema::TypeKind::dep_name)
            return false;
          after_type = first + q->second;
        } else if (k == Tk::identifier && next == Tk::less && s_->names_type_template(name_of(tok(first)))) {
          after_type = past_template_args(first + 1);
        } else if (k == Tk::identifier && next == Tk::ellipsis && kind(first + 2) == Tk::l_square) {
          auto after = pack_index_type_ahead(first);
          if (!after) return false;
          after_type = *after;
        } else if (transform_trait_ahead(first)) {
          return true;
        } else if (k != Tk::identifier || !s_->class_name(name_of(tok(first))).has_value()) {
          return false;
        }
      }
      Tk following = kind(after_type);
      if (following == Tk::l_brace) return false;  // `T{args}` is a functional conversion.
      if (following != Tk::l_paren) return true;
      if (statement && k != Tk::kw_typename && !unqualified_decltype)
        // An unnamed grouped pointer such as `int (*)(int)` cannot be a cast operand.
        return function_pointer_declarator_ahead(after_type, PointerLookahead::abstract);

      // Literals and expression-only unary operators cannot start parameter declarations. Keep the reading for
      // `T()` and `T(name)`, where the parentheses can form part of a declarator.
      u32 operand = after_type + 1;
      while (kind(operand) == Tk::l_paren) ++operand;
      Tk first_operand = kind(operand);
      if (lex::is_literal(first_operand) || first_operand == Tk::kw_true || first_operand == Tk::kw_false ||
          first_operand == Tk::kw_nullptr || first_operand == Tk::plus || first_operand == Tk::minus ||
          first_operand == Tk::plusplus || first_operand == Tk::minusminus || first_operand == Tk::tilde)
        return false;
      // Nor can `T(static_cast<U>(e))` or `T(sizeof x)`: no declarator begins with these keywords
      // or with `!` ([dcl.decl.general], [dcl.ambig.res], #2598).
      if (first_operand == Tk::kw_static_cast || first_operand == Tk::kw_const_cast ||
          first_operand == Tk::kw_reinterpret_cast || first_operand == Tk::kw_dynamic_cast ||
          first_operand == Tk::kw_sizeof || first_operand == Tk::kw_alignof || first_operand == Tk::kw_typeid ||
          first_operand == Tk::kw_new || first_operand == Tk::kw_noexcept || first_operand == Tk::kw_this ||
          first_operand == Tk::exclaim)
        return false;

      // An additive operator after a name cannot complete a grouped declarator.
      // Skip only parentheses opened before the name, staying inside `T(...)`.
      if (first_operand == Tk::identifier) {
        u32 after_name = operand + 1;
        for (u32 groups = operand - after_type - 1; groups != 0 && kind(after_name) == Tk::r_paren; --groups)
          ++after_name;
        if (kind(after_name) == Tk::plus || kind(after_name) == Tk::minus) return false;
        // Nor can a comma after a name that is no type: `T(name, 2)` is a functional
        // conversion, while `T(A, B)` with type names is an abstract function declarator.
        if (kind(after_name) == Tk::comma && !s_->class_name(name_of(tok(operand)))) return false;
      }

      // A grouped argument such as `T(name)` leaves both readings open. A later argument
      // can settle the entire list, as in `Holder value(T(name), 2)`.
      const u32 after_group = past_parentheses(after_type);
      if (kind(after_group) == Tk::star) return false;  // `T(name) * rhs` can only be an expression.
      if (k == Tk::kw_typename || unqualified_decltype) {
        if (kind(after_group) == Tk::period || kind(after_group) == Tk::arrow) return false;
        // Parentheses around an abstract function declarator can enclose its whole parameter list.
        u32 parameter_open = after_type;
        if (const u32 wrappers = operand - after_type - 1; wrappers != 0 &&
            past_parentheses(operand - 1) + wrappers == after_group)
          parameter_open = operand - 1;
        if (first_operand == Tk::identifier && !params_ahead(parameter_open) &&
            !grouped_declarator_ahead(after_type, after_group - 1, statement))
          return false;
      }
      if (kind(after_group) != Tk::comma) return true;
      first = after_group + 1;
    }
  }

  std::int64_t i64_of(sema::ConstId c) { return s_->world().values.as_signed(c); }

  static bool member_pointer_to_suffix(const Level& l) {
    const Level* inner = l.inner.get();
    while (inner && inner->pointers.empty() && inner->suffixes.empty()) inner = inner->inner.get();
    return inner && !inner->pointers.empty() && inner->pointers.front().owner.has_value();
  }

  // The type a declarator gives its name, built from the base type outwards ([dcl.meaning]).
  QualType build(Level& l, QualType t, const Suffix*& fn, Declarator& d, bool spells_type,
                 NamedExceptionSpec named_exception = NamedExceptionSpec::ordinary) {
    for (const Level::PtrOp& p : l.pointers) {
      if (p.owner) {
        if (p.restrict_at) {
          s_->diag(*p.restrict_at, Diag::restrict_member_pointer);
          d.ok = false;
        }
        if (!s_->types().valid_member_type(t)) {
          s_->diag(p.at, Diag::member_pointer_type, t);
          d.ok = false;
          return t;
        }
        if (!fn && s_->compatibility() == ast::Compatibility::gcc && s_->types().is_function(t)) {
          // GCC drops ref qualification when the function type is supplied by an alias.
          auto function = s_->ins().types.get<ast::TFunction>(s_->types().canonical(t));
          if (function.ref != ast::RefQual::none) {
            function.ref = ast::RefQual::none;
            t = s_->ins().intern_type(function);
          }
        }
        t = s_->types().add_cv(s_->types().member_pointer(*p.owner, t), p.cv);
        continue;
      }
      if (s_->types().is_cvref_function(t)) {
        s_->diag(p.at, Diag::indirection_to_qualified_function, t);
        d.ok = false;
        return t;
      }
      // [dcl.ptr], [dcl.ref]: no pointer to a reference, no reference to void.
      if (s_->types().is_reference(t) && p.op == Tk::star) {
        s_->diag(p.at, Diag::pointer_to_reference, t);
        d.ok = false;
        return t;
      }
      if (s_->types().is_void(t) && p.op != Tk::star) {
        s_->diag(d.begin, Diag::void_variable, s_->no_name());
        d.ok = false;
        return t;
      }
      // GNU restrict is accepted on pointer declarators without changing the built type.
      if (p.restrict_at && s_->types().is_function(t)) {
        s_->diag(*p.restrict_at, Diag::restrict_function_pointer);
        d.ok = false;
      }
      if (p.op == Tk::star) t = s_->types().add_cv(s_->types().pointer(t), p.cv);
      else t = p.op == Tk::amp ? s_->types().lvalue_ref(t) : s_->types().rvalue_ref(t);
    }
    for (auto s = l.suffixes.rbegin(); s != l.suffixes.rend(); ++s) {
      if (s->function) {
        // [dcl.fct]: a function cannot return a function or an array.
        if (s_->types().is_function(t) || s_->types().is_array(t)) {
          s_->diag(d.begin, Diag::function_returns_function);
          d.ok = false;
        }
        // `auto f() -> T`: the return type is T, and the declared type `auto` alone ([dcl.fct]/2).
        if (s->trailing) {
          if (s_->types().kind(t) != sema::TypeKind::placeholder || s_->types().rec(t).decltype_auto ||
              s_->types().rec(t).entity != ast::EntityId::none || sema::Types::cv(t) != sema::Cv::none) {
            s_->diag(d.begin, Diag::trailing_return_needs_auto);
            d.ok = false;
          }
          t = *s->trailing;
        }
        std::vector<QualType> ps;
        for (const Param& p : s->params) ps.push_back(p.type);
        std::string_view name = l.named ? s_->ins().names.spelling(l.name) : std::string_view{};
        bool allocation = sema::is_allocation_name(name);
        // [basic.stc.dynamic.deallocation]: a deallocation function without an explicit
        // exception specification is non-throwing.
        bool nonthrowing = sema::is_deallocation_name(name) && !s->has_noexcept;
        sema::ConstId noexcept_parameter = sema::ConstId::none;
        // [temp.deduct.type]: retain a boolean parameter in a function type's exception
        // specification. A partial specialization can deduce it, and a type alias substitutes it.
        if (s->has_noexcept && !s->noexcept_tokens && !l.named && d.ok && s->noexcept_condition &&
            (spells_type || (in_params_ && l.inner && !member_pointer_to_suffix(l)))) {
          Ex operand = *s->noexcept_condition;
          while (auto paren = s_->as<ast::Paren>(operand)) operand.id = paren->operand.id;
          if (auto literal = s_->as<ast::Literal>(operand);
              literal && s_->types().is(literal->info.type, Builtin::bool_) &&
              s_->ins().values.is<ast::VDepParam>(literal->value) &&
              s_->ins().values.get<ast::VDepParam>(literal->value).depth != sema::dependent_depth)
            noexcept_parameter = literal->value;
        }
        const bool keep_named_exception = named_exception == NamedExceptionSpec::defaulted_assignment && name == "operator=";
        // Bare `noexcept` does not need substitution when a class template's member is used.
        const bool bare_member_exception = (named_exception == NamedExceptionSpec::class_member ||
                                            named_exception == NamedExceptionSpec::deferred_class_member) &&
                                           l.named && !s->noexcept_condition;
        if (noexcept_parameter == sema::ConstId::none && s->has_noexcept && !s->noexcept_tokens &&
            (allocation || keep_named_exception || bare_member_exception || member_pointer_to_suffix(l) ||
             (spells_type && !l.inner) || (!s->noexcept_condition && !l.named) ||
             (d.ok && !s_->templated()))) {
          nonthrowing = noexcept_value(s->noexcept_condition, d.ok);
        } else if (noexcept_parameter == sema::ConstId::none && s->has_noexcept && !s->noexcept_tokens && !l.named && d.ok) {
          // In a templated context, the function type of a pointer, reference or other unnamed
          // declarator with a condition that is not value-dependent is decided here; a dependent
          // one, by the instantiation that replays this declarator ([temp.dep.constexpr]). A named
          // function's keeps its written form for matching redeclarations.
          bool dependent = false;
          const bool value = noexcept_value(s->noexcept_condition, d.ok, &dependent);
          if (!dependent) nonthrowing = value;
        }
        const auto type_linkage = sema::function_type_linkage(linkage_, s_->compatibility());
        t = s_->types().function(t, ps, s->variadic, type_linkage, s->cv, s->ref, nonthrowing, noexcept_parameter);
        fn = &*s;
      } else if (!s->unknown_bound && !s->dependent_bound && s->bound == 0) {
        d.ok = false;  // the bound was diagnosed when parsed
      } else if (!s_->types().is_object(t) ||
                 (s_->types().is_array(t) && s_->types().rec(t).bound_value == sema::ConstId::none)) {
        // [dcl.array]: an element cannot be a reference, a function, void or an unknown-bound array.
        s_->diag(d.begin, Diag::invalid_array_element, t);
        d.ok = false;
      } else if (s->unknown_bound) {
        d.unknown_bound = true;
        t = s_->types().array_unknown(t);
      } else if (s->dependent_bound) {
        t = s_->types().array_dependent(t, *s->dependent_bound);
      } else {
        if (!s_->valid_array_extent(t, s->bound, d.begin)) d.ok = false;
        t = s_->types().array(t, s->bound);
      }
    }
    if (l.inner) return build(*l.inner, t, fn, d, spells_type, named_exception);
    d.name = l.name;
    d.named = l.named;
    d.name_at = l.name_at;
    d.qualified = l.qualified;
    d.qualifier = l.qualifier;
    d.qualifier_at = l.qualifier_at;
    d.scope = l.scope;
    d.template_args = l.template_args;
    d.template_args_at = l.template_args_at;
    d.replay_template_args_at = l.replay_template_args_at;
    d.pack = l.pack;
    d.attributes = l.attributes;
    d.annotations = std::move(l.annotations);
    return t;
  }

  // An exception specification on a function declarator ([except.spec]).
  void exception_specifier(Suffix& suffix, bool& ok, bool defer = false) {
    const u32 begin = index();
    suffix.has_noexcept = accept(Tk::kw_noexcept);
    if (!suffix.has_noexcept || !accept(Tk::l_paren)) return;
    if (defer) {
      unsigned depth = 1;
      while (!at_end() && depth) {
        if (is(Tk::l_paren)) ++depth;
        if (is(Tk::r_paren)) --depth;
        bump();
      }
      if (depth) {
        s_->diag(pos(), Diag::unexpected_token, kind());
        ok = false;
      } else {
        suffix.noexcept_tokens = {begin, index()};
      }
      return;
    }
    DisableDependentDecayCopy disable{dependent_decay_copy_body};
    const int saved = std::exchange(angle_, 0);
    Ex e = constant_expression();
    angle_ = saved;
    ok = e.ok() && expect(Tk::r_paren) && ok;
    suffix.noexcept_condition = e;
  }

  // An explicit-specifier, after `explicit` ([dcl.fct.spec]). Without a condition it is
  // `explicit(true)`. A condition is a contextually converted constant expression of type bool.
  // One that is value-dependent has no value yet; with `want_atom` it is also kept as an atom,
  // read again once the template's arguments are known ([temp.deduct.general]). As in an atomic
  // constraint, a type trait with dependent operands waits for them. None if it is diagnosed.
  struct ExplicitSpec {
    std::optional<bool> value;
    sema::ConstId atom = sema::ConstId::none;
  };
  // An explicit-specifier's condition `e` as a contextually converted constant expression of type
  // bool ([dcl.fct.spec], [expr.const.const]): from bool, an integral type or an enumeration,
  // without narrowing. Its value, or none: value-dependent (`dependent` set) or diagnosed. A class
  // operand needs a conversion function, which is not supported yet.
  std::optional<bool> explicit_condition_value(Ex e, bool& dependent) {
    Ex operand = s_->rvalue(e);
    const QualType type = sema::Types::unqualified(s_->types().canonical(operand.type()));
    if (!s_->types().is_dependent(type)) {
      if (s_->types().is_class(type)) {
        s_->diag(operand.begin, Diag::explicit_class_condition, type);
        return std::nullopt;
      }
      if (!s_->types().is_integral(type) && !s_->types().is_enum(type)) {
        s_->diag(operand.begin, Diag::explicit_condition_type, type);
        return std::nullopt;
      }
    }
    Ex condition = s_->to_bool(operand, operand.begin);
    if (!condition.ok()) return std::nullopt;
    sema::Evaluated result = sema::Evaluator(*s_, questions()).evaluate(condition);
    if (result.value) {
      if (s_->narrows(operand, condition.type())) {
        s_->diag(operand.begin, Diag::explicit_narrowing, operand.type());
        return std::nullopt;
      }
      return s_->world().values.as_signed(*result.value) != 0;
    }
    if (result.dependent) dependent = true;
    else s_->diag(condition.begin, Diag::not_constant, result.reason);
    return std::nullopt;
  }

  std::optional<ExplicitSpec> explicit_specifier(bool want_atom) {
    if (!accept(Tk::l_paren)) return ExplicitSpec{true};
    const int saved = std::exchange(angle_, 0);
    const u32 begin = pos();
    Ex e = [&] {
      const sema::Sema::ConstraintAtomScope scope{*s_};
      return constant_expression();
    }();
    const u32 end = pos();
    const u32 end_index = i_;
    angle_ = saved;
    if (!e.ok() || !expect(Tk::r_paren)) return std::nullopt;
    bool dependent = false;
    auto value = explicit_condition_value(e, dependent);
    if (value) return ExplicitSpec{*value};
    if (!dependent) return std::nullopt;
    ExplicitSpec spec;
    if (want_atom) {
      // The template parameters it names: the atom's parameter mapping's ([temp.constr.atomic]/1).
      std::vector<NameId> names;
      for (u32 j = begin_ + begin; j < end_index; ++j)
        if (r_->tokens[j].kind == Tk::identifier) names.push_back(name_of(r_->tokens[j]));
      spec.atom = s_->atom(begin, end, names);
    }
    return spec;
  }

  // The value of a noexcept-specifier's condition ([except.spec]/2). With `dependent`, a
  // value-dependent condition sets it instead of being diagnosed.
  bool noexcept_value(const std::optional<Ex>& condition, bool& ok, bool* dependent = nullptr) {
    if (!condition) return true;
    Ex operand = s_->rvalue(*condition);
    Ex e = s_->to_bool(operand, operand.begin);
    sema::Evaluated result = sema::Evaluator(*s_, questions()).evaluate(e);
    if (result.value) {
      if (s_->narrows(operand, e.type())) {
        s_->diag(operand.begin, Diag::noexcept_narrowing, operand.type());
        ok = false;
      }
      return s_->world().values.as_signed(*result.value) != 0;
    }
    if (result.dependent && dependent) {
      *dependent = true;
      return false;
    }
    if (result.dependent) s_->diag(e.begin, Diag::not_supported, Tk::kw_noexcept);
    else if (e.ok()) s_->diag(e.begin, Diag::not_constant, result.reason);
    ok = false;
    return false;
  }

  // `( parameter-declaration-clause ) cv-qualifier-seq` of a constructor or destructor, whose
  // declarator-id the caller has read ([class.ctor], [class.dtor]).
  Suffix function_suffix(bool& ok) {
    if (!expect(Tk::l_paren)) {
      ok = false;
      return {};
    }
    Suffix s = parameters(ok);
    if (s.explicit_object_at) {  // [class.ctor.general]/1, [class.dtor]/1
      s_->diag(*s.explicit_object_at, Diag::explicit_object_position);
      ok = false;
    }
    int cv = 0;
    while (is(Tk::kw_const) || is(Tk::kw_volatile)) {
      cv |= is(Tk::kw_const) ? 1 : 2;
      bump();
    }
    s.cv = sema::Cv(cv);
    return s;
  }

  // parameter-declaration-clause ([dcl.fct]), after its `(`.
  Suffix parameters(bool& ok) {
    ++in_params_;
    Suffix s = parameter_list(ok);
    --in_params_;
    // [basic.scope.param]: parameter names are distinct.
    for (std::size_t i = 0; i < s.params.size(); ++i)
      for (std::size_t j = 0; j < i; ++j)
        if (s.params[i].name == s.params[j].name && s.params[i].name != s_->no_name() &&
            !(s.params[i].element && s.params[j].element))  // a pack's elements share its name
          s_->diag(s.params[i].at, Diag::redeclared_local, s.params[i].name);
    return s;
  }
  Suffix parameter_list(bool& ok) {
    Suffix s;
    s.function = true;
    bool invention_failed = false;  // diagnosed: the placeholder stays
    if (is(Tk::kw_void) && kind(1) == Tk::r_paren) {
      bump();
      bump();
      return s;
    }
    while (!is(Tk::r_paren) && !at_end()) {
      if (accept(Tk::ellipsis)) {
        s.variadic = true;
        break;
      }
      u32 at = pos();
      DeclAttributes param_attrs;
      skip_attributes(&param_attrs, attr_std | attr_gnu);
      // [dcl.fct]/3: `this` begins an explicit object parameter, only the first one; whether
      // the declarator may have one is its declaration's to check ([dcl.fct]/6).
      bool explicit_object = false;
      if (is(Tk::kw_this)) {
        if (!s.params.empty()) {
          s_->diag(at, Diag::explicit_object_position);
          ok = false;
        }
        bump();
        explicit_object = true;
        s.explicit_object_at = at;
      }
      s_->begin_pattern();
      parameter_specifiers_ = true;
      DeclSpec spec = decl_specifiers(false, nullptr, false, false, (placeholder_params && in_params_ == 1) || inventing());
      if (spec.is_static || spec.is_extern || spec.is_inline || spec.is_constexpr) {
        s_->diag(at, Diag::not_supported, Tk::kw_static);
        ok = false;
      }
      bool saved = std::exchange(packs_in_declarators_, true);
      Declarator d = declarator(spec.type, true);
      packs_in_declarators_ = saved;
      // A function parameter pack owns its expansion even inside a template argument.
      // Ordinary parameters still contribute their packs to the enclosing pattern.
      s_->end_pattern(d.pack, at, pos(), /*record=*/false);
      if (param_attrs.has_any_init_priority() || spec.attributes.has_any_init_priority() ||
          d.attributes.has_any_init_priority()) {
        s_->diag(d.named ? d.name_at : at, Diag::attributes_not_allowed);
        ok = false;
      }
      ok = ok && spec.ok && d.ok;
      QualType t = d.type;
      // [dcl.fct]/5: arrays and functions decay; top-level cv is dropped.
      if (s_->types().is_array(t)) t = s_->types().pointer(s_->types().rec(t).inner);
      else if (s_->types().is_function(t)) {
        if (s_->types().is_cvref_function(t)) {
          s_->diag(at, Diag::indirection_to_qualified_function, t);
          ok = false;
        } else {
          t = s_->types().pointer(t);
        }
      }
      if (s_->types().is_void(t)) {
        s_->diag(at, Diag::void_parameter);
        ok = false;
      }
      // An abbreviated function template's placeholder parameter: its invented type parameter
      // ([dcl.fct]/22), a pack for `auto... xs`.
      // An explicit object parameter's stays a placeholder, not supported yet (#1791).
      if (inventing() && !explicit_object && s_->types().has_placeholder(t)) {
        if (auto invented = invent_template_parameter(t, d.pack, at, abbreviated->constraints,
                                                      abbreviated->open && !abbreviated->opened, /*written=*/true)) {
          abbreviated->opened = true;
          ++abbreviated->invented;
          t = *invented;
        } else {
          ok = false;
          invention_failed = true;
        }
      }
      // `T...` with no pack in T is `T, ...` ([dcl.fct]/3).
      // A generic lambda's `auto... xs` names the pack its placeholder invents (lambda_expression).
      if (explicit_object && d.pack) {  // [dcl.fct]/3: not a pack
        s_->diag(at, Diag::explicit_object_position);
        ok = false;
      }
      if (d.pack && !s_->names_pack(t) && !(placeholder_params && s_->types().has_placeholder(t))) {
        if (d.named) {
          s_->diag(d.name_at, Diag::expansion_without_pack);
          ok = false;
        }
        s.params.push_back({t, s_->no_name(), at});
        s.variadic = true;
        break;
      }
      if (d.pack) {
        // A function parameter pack; in an instantiation its elements are the parameters
        // ([temp.variadic]/8).
        QualType e = s_->types().pack_expansion(t);
        std::array<ast::TemplateArg, 1> one{s_->templates().type_arg(e)};
        if (auto xs = s_->expand_bound(one)) {
          for (const ast::TemplateArg& x : *xs)
            s.params.push_back({x.type, d.named ? d.name : s_->no_name(), d.named ? d.name_at : at, false, true});
          if (xs->empty() && d.named) s.empty_packs.push_back(d.name);
        } else {
          s.params.push_back({e, d.named ? d.name : s_->no_name(), d.named ? d.name_at : at, true, false});
        }
        if (accept(Tk::ellipsis)) {  // `Ts......`: a pack, then a C ellipsis ([dcl.fct]/3)
          s.variadic = true;
          break;
        }
        if (!accept(Tk::comma)) break;
        continue;
      }
      // The parameter keeps its top-level cv as a variable of the body; the function type drops
      // it (`function_type` adjusts).
      s.params.push_back({t, d.named ? d.name : s_->no_name(), d.named ? d.name_at : at});
      s.params.back().explicit_object = explicit_object;
      if (accept(Tk::ellipsis)) {  // `int x...` is `int x, ...` ([dcl.fct]/3)
        s.variadic = true;
        break;
      }
      if (accept(Tk::equal)) {
        if (member_template_name && !placeholder_params && in_params_ == 1) {
          u32 begin = index();
          std::map<u32, bool> template_probes;
          scan_member_default(s.params, template_probes);
          s.params.back().default_tokens = {begin, index()};
        } else {
          const u32 saved_context = s_->immediate_context;
          if (consteval_parameter_defaults && in_params_ == 1) ++s_->immediate_context;
          s.params.back().default_arg = parameter_default_argument(t, s.params);
          s_->immediate_context = saved_context;
          if (s.params.back().default_arg == NodeId::none) ok = false;  // diagnosed
        }
      }
      if (!accept(Tk::comma)) break;
      if (is(Tk::ellipsis)) {
        bump();
        s.variadic = true;
        break;
      }
    }
    ok = expect(Tk::r_paren) && ok;
    // A placeholder parameter makes an abbreviated function template ([dcl.fct]/22, #286), or a
    // generic lambda (#281); in a function type it is not allowed ([dcl.spec.auto.general]/2).
    if (!placeholder_params && !invention_failed)
      for (const Param& p : s.params)
        if (s_->types().has_placeholder(p.type)) {
          s_->diag(p.at, Diag::not_supported, Tk::kw_auto);
          ok = false;
          break;
        }
    return s;
  }
  // The splitter's classification of a name declared anywhere in the enclosing class(es).
  std::function<std::optional<bool>(NameId, EntityId)> member_template_name;

  // Capture the initializer-clause before its complete-class lookup context is available.
  bool scan_member_default(std::span<const Param> params, std::map<u32, bool>& template_probes,
                           bool template_probe = false) {
    deep_enough();
    std::vector<Tk> closes;
    unsigned angles = template_probe ? 1 : 0;
    unsigned conditionals = 0;
    while (!at_end()) {
      Tk k = kind();
      if (closes.empty()) {
        if (k == Tk::r_paren || k == Tk::r_brace || k == Tk::semi) break;
        if (k == Tk::question) ++conditionals;
        if (k == Tk::colon && conditionals != 0) --conditionals;
        if (conditionals == 0 && ((k == Tk::comma && angles == 0) || (template_probe && k == Tk::equal))) break;
        if (angles != 0 && (k == Tk::greater || k == Tk::greatergreater)) {
          unsigned closed = k == Tk::greater ? 1 : 2;
          angles -= std::min(angles, closed);
          if (template_probe && angles == 0) return true;
        }
        if (auto args = member_default_template_args(params, template_probes)) {
          seek(index() + *args + 1);
          ++angles;
          continue;
        }
      }
      if (k == Tk::l_paren) closes.push_back(Tk::r_paren);
      if (k == Tk::l_square) closes.push_back(Tk::r_square);
      if (k == Tk::l_brace) closes.push_back(Tk::r_brace);
      if (!closes.empty() && k == closes.back()) closes.pop_back();
      bump();
    }
    return false;
  }

  std::optional<u32> member_default_template_args(std::span<const Param> params, std::map<u32, bool>& template_probes) {
    if ((is(Tk::kw_static_cast) || is(Tk::kw_reinterpret_cast) || is(Tk::kw_dynamic_cast)) && kind(1) == Tk::less)
      return 1;
    if (is(Tk::kw_template) && kind(1) == Tk::identifier && kind(2) == Tk::less) return 2;
    if ((is(Tk::period) || is(Tk::arrow)) && kind(1) == Tk::identifier && kind(2) == Tk::less) {
      // Lookup of a template through an object needs the type of the expression. A balanced
      // template-id cannot cross the '=' of a following defaulted parameter.
      u32 start = index();
      auto [probe, fresh] = template_probes.try_emplace(start, false);
      if (fresh) {
        seek(start + 3);
        probe->second = scan_member_default(params, template_probes, true);
        seek(start);
      }
      if (probe->second) return 2;
    }
    if ((is(Tk::identifier) && kind(1) == Tk::coloncolon) || is(Tk::coloncolon)) {
      u32 name = 0;
      // Resolve the non-template prefix only. Forming a specialization here could try to
      // evaluate arguments before the enclosing class is complete.
      std::optional<sema::Sema::Scope> scope;
      if (is(Tk::coloncolon)) {
        scope = sema::Sema::global_scope();
        name = 1;
      }
      while (kind(name) == Tk::identifier && kind(name + 1) == Tk::coloncolon) {
        NameId qualifier = name_of(tok(name));
        scope = scope ? s_->scope_member(*scope, qualifier) : s_->scope_named(qualifier);
        if (!scope) return std::nullopt;
        name += 2;
      }
      bool keyword = kind(name) == Tk::kw_template;
      if (keyword) ++name;
      if (kind(name) != Tk::identifier || kind(name + 1) != Tk::less) return std::nullopt;
      NameId n = name_of(tok(name));
      if (keyword) return name + 1;
      if (scope && (s_->scope_names_template(*scope, n) ||
                    (scope->type && s_->types().is_class(*scope->type) &&
                     (s_->types().class_of(*scope->type) == s_->current_class ||
                      s_->encloses_current_class(s_->types().class_of(*scope->type))) &&
                     member_template_name(n, s_->types().class_of(*scope->type)).value_or(false)) ||
                    (scope->ns && (s_->namespace_template(*scope->ns, n, ast::DeclKind::variable) ||
                                   s_->namespace_template(*scope->ns, n, ast::DeclKind::concept_) ||
                                   s_->namespace_type_template(*scope->ns, n)))))
        return name + 1;
      return std::nullopt;
    }
    if (!is(Tk::identifier) || kind(1) != Tk::less) return std::nullopt;
    NameId n = name_of(tok());
    if (std::ranges::contains(params, n, &Param::name)) return std::nullopt;
    auto member = member_template_name(n, EntityId::none);
    if (member ? *member : (s_->is_template_name(n) || s_->names_type_template(n))) return 1;
    return std::nullopt;
  }

  NodeId parameter_default_argument(QualType type, std::span<const Param> params) {
    s_->push_scope();
    struct EndScope {
      sema::Sema& sema;
      ~EndScope() { sema.pop_scope(); }
    } scope{*s_};
    for (const Param& param : params)
      if (param.name != s_->no_name())
        s_->declare_local(param.name, param.type,
                          sema::local_flag::parameter | sema::local_flag::default_argument_parameter, param.at, false);
    if (in_params_ == 1 && s_->declaration_part && s_->current_class == EntityId::none && s_->template_scopes.empty()) {
      // [dcl.fct.default]: a namespace declaration supplies lookup for this TU-local closure.
      const auto item = s_->ins().items.fp(s_->item());
      const auto discriminator = ast::mix(ast::mix(ast::seed("ycxx.parse.parameter-default-closure"), item), u64(pos()));
      const sema::Sema::ClosureOwnerScope owner(
          *s_, sema::Sema::ClosureOwner{questions().enclosing_namespace(), ast::Linkage::internal, discriminator});
      return default_argument(type);
    }
    return default_argument(type);
  }

  // Bind the written names and check copy-initialization ([dcl.fct.default]/1, /5).
  // Keep the written range for dependent defaults.
  NodeId default_argument(QualType t) {
    const u32 source_begin = pos();
    const auto calls_before = s_->dependent_calls.size();
    sema::Sema::DefaultSourceScope source(*s_);
    // Not in the parameters of a parameter's own function type ([dcl.fct.default]/3).
    if (in_params_ > 1) s_->diag(pos(), Diag::default_arg_not_allowed);
    Ex e;
    bool ref = s_->types().is_reference(t);
    if (is(Tk::l_brace)) {
      auto b = braced_init_list();
      if (!b) return NodeId::none;
      if (ref && !s_->types().is_class(s_->types().referee(t)) &&
          b->clauses.size() == 1 && !b->clauses[0].list && !b->clauses[0].designated)
        e = s_->bind_reference(b->clauses[0].expr, t, b->clauses[0].begin, false);
      else
        e = s_->list_init(sema::Types::unqualified(t), *b, sema::Construction::copy_list);
    } else {
      Ex a = assignment_expression();
      if (!a.ok()) return NodeId::none;
      e = s_->types().is_dependent(t) || s_->dependent(a) ? a
          : ref                                             ? s_->bind_reference(a, t, a.begin, false)
                                                            : s_->convert(a, t, a.begin);
    }
    if (!e.ok()) return NodeId::none;
    ast::DefaultArg value{};
    value.source = s_->item();
    value.dependent_calls = s_->builder().seq(std::span<const u32>{});
    if (s_->types().is_dependent(t) || s_->dependent(e)) {
      e = s_->dependent_node({e}, e.begin, e.end);
      value.source_begin = source_begin;
      value.source_end = pos();
      value.dependent_calls = s_->builder().seq(std::span<const u32>(s_->dependent_calls).subspan(calls_before));
    } else if (source.observed.line || source.observed.descriptor_type != ast::EntityId::none) {
      e = s_->node(ast::DefaultSourceContext{.info = e.info, .arg = sema::Sema::at(e, e.begin),
                                             .observes_line = source.observed.line,
                                             .descriptor_type = source.observed.descriptor_type},
                   e.begin, e.end, e.info);
    }
    value.info = e.info;
    value.arg = sema::Sema::at(e, e.begin);
    return s_->node(value, e.begin, e.end, e.info).id;
  }

  // A default member initializer after its optional `=` ([class.mem.general]).
  Ex member_initializer(QualType type, bool braced, sema::Construction form) {
    u32 begin = pos();
    return braced ? s_->list_init(type, *braced_init_list(), form)
                  : s_->convert(assignment_expression(), type, begin);
  }

  // Set while a lambda's parameters are read, which check their placeholders themselves.
  bool placeholder_params = false;
  // An abbreviated function template's head ([dcl.fct]/22), set by the caller of a function
  // declaration's declarator. Each placeholder in a parameter's type invents a type template
  // parameter, appended to the innermost template scope; `open` asks for a new scope, one level
  // inside the enclosing heads, at the first one. The invented parameters' type-constraints are
  // associated constraints after the head's requires-clause ([temp.constr.decl]/3.3).
  struct AbbreviatedHead {
    bool open = false;
    bool opened = false;
    u16 invented = 0;
    std::vector<ConstId> constraints;
  };
  AbbreviatedHead* abbreviated = nullptr;
  // Whether a parameter read now is one of the declaration's own, whose placeholder invents.
  bool inventing() const { return abbreviated && in_params_ == 1; }

  // The invented type template parameter for a parameter of placeholder type `t` ([dcl.fct]/22,
  // [expr.prim.lambda.closure]/7), appended to the innermost template scope, or to a new one if
  // `open`; a template parameter pack for `auto... xs` ([dcl.fct]/23). Its type-constraint's
  // normal form goes to `constraints`, and with `written` its written form to the parameter, as a
  // template-head's (the mangling reads it). Returns `t` with the placeholder replaced; none if
  // diagnosed.
  std::optional<QualType> invent_template_parameter(QualType t, bool pack, u32 at, std::vector<ConstId>& constraints,
                                                    bool open, bool written = false) {
    if (open) s_->template_scopes.emplace_back();
    auto& head = s_->template_scopes.back();
    ast::TemplateParamSema inv{};
    inv.name = s_->invented_name();
    inv.kind = ast::TemplateArgKind::type;
    inv.depth = head.empty() ? u16(s_->template_scopes.size() - 1) : head.front().depth;
    inv.index = u16(head.size());
    inv.pack = u8(pack);
    inv.type = s_->types().template_param(inv.depth, inv.index, pack);
    inv.default_ = {ast::TemplateArgKind::type, s_->builtin(Builtin::void_), sema::ConstId::none};
    inv.params = s_->world().ins.intern_seq(std::span<const ast::TemplateParamSema>{});
    auto placeholder = s_->types().rec(t);
    while (placeholder.kind != sema::TypeKind::placeholder) placeholder = s_->types().rec(placeholder.inner);
    if (placeholder.entity != EntityId::none) {
      if (pack) {
        s_->diag(at, Diag::not_supported, Tk::ellipsis);
        return std::nullopt;
      }
      auto constraint_concept = questions().template_decl(placeholder.entity);
      if (!constraint_concept) return std::nullopt;
      // BOOTSTRAP: GCC 16.2 at -O3 reports array bounds when appending to the
      // one-element initializer-list vector. Reserve the full argument count first.
      const auto explicit_args = s_->ins().seqs.elements(placeholder.args);
      std::vector<ast::TemplateArg> args;
      args.reserve(explicit_args.size() + 1);
      args.push_back(s_->templates().type_arg(inv.type));
      for (const auto& arg : explicit_args) args.push_back(arg);
      if (written) inv.type_constraint = written_concept(*constraint_concept, explicit_args);
      auto normal = s_->concept_constraint(*constraint_concept, args, at);
      if (!normal) return std::nullopt;
      constraints.push_back(*normal);
    }
    head.push_back(inv);
    sema::Bindings invent;
    invent.placeholder = inv.type;
    auto r = s_->templates().substitute(t, invent);
    if (!r || s_->types().rec(t).decltype_auto) {
      s_->diag(at, Diag::auto_not_allowed);
      return std::nullopt;
    }
    return *r;
  }
  // Set by a caller whose declaration can declare a variable with a placeholder for a deduced
  // class type ([dcl.type.class.deduct]/1): a class template's name without arguments.
  // The next decl_specifiers reads a namespace-scope or member declaration's, whose constrained
  // placeholder can be a function's return type ([dcl.spec.auto.general]/3). The caller checks
  // the declarator with `leading_return_constraint_ok` (#3069).
  bool leading_return_constraint_ = false;
  bool deduced_class_ok = false;
private:
  bool qualified_deduced_ok_ = false;  // `qualified_type` may name a deduced class type
public:
  void skip_param() {
    int depth = 0;
    while (!at_end()) {
      Tk k = kind();
      if (depth == 0 && (k == Tk::comma || k == Tk::r_paren)) return;
      if (k == Tk::l_paren) ++depth;
      if (k == Tk::r_paren) --depth;
      bump();
    }
  }

  // ------------------------------------------------------------ [temp]

  // A template-head ([temp.pre]): `template < template-parameter-list >`, whose parameters belong
  // to the head at `depth`. The head's scope is pushed on sema's template scopes, for the caller
  // to pop at the end of the declaration; each parameter is in scope from the end of its own
  // declaration ([basic.scope.pdecl]), so later ones and their defaults may name it. Not yet:
  // template template parameters, packs and type-constraints.
  // `keyword` false: a lambda's template-parameter-list, without `template` ([expr.prim.lambda.general]).
  struct LambdaValueDefault {
    u16 index;
    std::pair<u32, u32> tokens;
  };

  std::span<const LambdaValueDefault> lambda_value_defaults() const { return lambda_value_defaults_; }

  bool template_head(u16 depth, bool keyword = true, bool template_parameter_head = false,
                     bool defer_lambda_defaults = false) {
    s_->template_scopes.emplace_back();
    s_->head_constraints.clear();
    if ((keyword && !expect(Tk::kw_template)) || !expect(Tk::less)) return false;
    bool ok = true;
    ++angle_;
    if (!is(Tk::greater)) {
      do {
        auto p = template_parameter(depth, u16(s_->template_scopes.back().size()), ok, template_parameter_head,
                                    defer_lambda_defaults);
        if (!p) break;
        // [temp.param]: the names of a head's parameters are distinct.
        for (const ast::TemplateParamSema& q : s_->template_scopes.back())
          if (q.name == p->name && p->name != s_->no_name()) {
            s_->diag(pos() - 1, Diag::redeclared_local, p->name);
            ok = false;
          }
        s_->template_scopes.back().push_back(*p);
      } while (accept(Tk::comma));
    }
    --angle_;
    return expect(Tk::greater) && ok;
  }

  bool template_type_default(ast::TemplateParamSema& p) {
    const u32 ranks = deferred_rank_checks_;
    auto type = type_id(/*placeholder_ok=*/false, /*retain_alias_checks=*/true);
    if (!type) return false;
    p.has_default = 1;
    p.rank_type_default = deferred_rank_checks_ != ranks;
    p.default_ = s_->templates().type_arg(*type);
    return true;
  }

  std::optional<ast::TemplateParamSema> template_parameter(u16 depth, u16 index, bool& ok, bool template_parameter_head,
                                                           bool defer_lambda_defaults) {
    ast::TemplateParamSema p{};
    p.depth = depth;
    p.index = index;
    p.name = s_->no_name();
    p.default_ = {ast::TemplateArgKind::type, s_->builtin(Builtin::void_), sema::ConstId::none};
    bool type_param = (is(Tk::kw_class) || is(Tk::kw_typename)) &&
                      (kind(1) == Tk::comma || kind(1) == Tk::greater || kind(1) == Tk::equal || kind(1) == Tk::ellipsis ||
                       (kind(1) == Tk::identifier && kind(2) != Tk::coloncolon));
    if (is(Tk::kw_template)) return template_template_parameter(p, ok);
    // A type-constraint ([temp.param]/2): `C T`, `C<args> T`, `N::C T`: a type parameter whose
    // constraint is `C<T, args…>` ([temp.constr.decl]/3).
    u32 concept_name = 0;
    std::optional<ast::TemplateParamSema> dependent_concept;
    if (template_parameter_head && is(Tk::identifier) && kind(1) != Tk::coloncolon)
      if (const auto* named = s_->template_param(name_of(tok())); named && named->concept_template) dependent_concept = *named;
    const auto c = type_constraint_ahead(concept_name);
    if (c || dependent_concept) {
      u32 at = pos();
      if (dependent_concept && s_->compatibility() != ast::Compatibility::clang) {
        s_->diag(at, Diag::concept_dependent_template_head);
        ok = false;
      }
      for (u32 j = 0; j <= concept_name; ++j) bump();  // its nested-name-specifier and name
      std::vector<ast::TemplateArg> cargs;
      if (is(Tk::less)) {
        auto a = template_argument_list();
        if (!a) {
          ok = false;
          return std::nullopt;
        }
        cargs = *a;
      }
      p.pack = u8(accept(Tk::ellipsis));
      p.kind = ast::TemplateArgKind::type;
      p.type = s_->types().template_param(depth, index, p.pack != 0);
      if (is(Tk::identifier)) {
        p.name = name_of(tok());
        bump();
      }
      p.type_constraint = dependent_concept ? s_->concept_parameter_id(*dependent_concept, cargs) : written_concept(*c, cargs);
      cargs.insert(cargs.begin(), s_->templates().type_arg(p.type));
      auto normal = dependent_concept ? s_->templates().substitute_constraint(s_->concept_parameter_id(*dependent_concept, cargs), {})
                                      : s_->concept_constraint(*c, cargs, at);
      if (normal) {
        if (p.pack) {
          const std::array packs{u32(depth) << 16 | index};
          *normal = s_->ins().intern_value(ast::VFoldConstraint{
              *normal, ConstId::none, s_->ins().intern_seq(std::span<const u32>(packs)), 0,
              s_->ins().intern_seq(std::span<const ast::FoldPackBinding>{}),
              s_->compatibility() == ast::Compatibility::gcc});
        }
        s_->head_constraints.push_back(*normal);
      }
      if (!p.pack && accept(Tk::equal) && !template_type_default(p)) {
        ok = false;
        return std::nullopt;
      }
      return p;
    }
    if (type_param) {
      // A type-parameter ([temp.param]/1), with a default type-id; `class... Ts` is a pack.
      bump();
      if (accept(Tk::ellipsis)) {
        p.pack = 1;
        p.kind = ast::TemplateArgKind::type;
        p.type = s_->types().template_param(depth, index, true);
        if (is(Tk::identifier)) {
          p.name = name_of(tok());
          bump();
        }
        return p;
      }
      if (is(Tk::identifier)) {
        p.name = name_of(tok());
        bump();
      }
      p.kind = ast::TemplateArgKind::type;
      p.type = s_->types().template_param(depth, index);
      if (accept(Tk::equal) && !template_type_default(p)) {
        ok = false;
        return std::nullopt;
      }
      return p;
    }
    // A non-type template parameter: a parameter-declaration, whose array or function type is
    // adjusted to a pointer and whose top-level cv-qualifiers are ignored ([temp.param]/10, /6).
    u32 at = pos();
    DeclSpec spec = decl_specifiers();
    bool saved = std::exchange(packs_in_declarators_, true);
    Declarator d = declarator(spec.type, true);
    packs_in_declarators_ = saved;
    if (!spec.ok || !d.ok) {
      ok = false;
      return std::nullopt;
    }
    p.pack = d.pack;
    QualType t = d.type;
    if (s_->types().is_array(t)) t = s_->types().pointer(s_->types().rec(t).inner);
    else if (s_->types().is_function(t)) t = s_->types().pointer(t);
    t = sema::Types::unqualified(t);
    // `auto X`, `decltype(auto) X`, `auto... Xs` ([temp.param]/7): each argument deduces the
    // parameter's type ([temp.arg.nontype]/1, [dcl.type.auto.deduct]). Inside the template that
    // type is dependent, the parameter's own position, so `decltype(X)` names it.
    if (s_->types().kind(t) == sema::TypeKind::placeholder) {
      const sema::TypeRec r = s_->types().rec(t);
      if (r.entity != sema::EntityId::none) {  // `C auto X` (#286)
        s_->diag(at, Diag::not_supported, Tk::kw_auto);
        ok = false;
        return std::nullopt;
      }
      p.placeholder = r.decltype_auto ? ast::Placeholder::decltype_auto : ast::Placeholder::auto_;
      t = s_->types().template_param(depth, index, p.pack != 0);
    } else if (s_->types().is_reference(t) && !s_->types().rec(t).rvalue_ref &&
               s_->types().kind(s_->types().referee(t)) == sema::TypeKind::placeholder) {
      const QualType inner = s_->types().referee(t);
      const auto r = s_->types().rec(inner);
      const auto cv = sema::Types::cv(inner);
      if (r.decltype_auto || r.entity != sema::EntityId::none || (cv != ast::Cv::none && cv != ast::Cv::const_)) {
        s_->diag(at, Diag::not_supported, Tk::kw_auto);
        ok = false;
        return std::nullopt;
      }
      p.placeholder = cv == ast::Cv::const_ ? ast::Placeholder::const_lvalue_auto : ast::Placeholder::lvalue_auto;
      t = s_->types().template_param(depth, index, p.pack != 0);
    } else if (s_->types().has_placeholder(t)) {  // Other compound placeholder types (#1401).
      s_->diag(at, Diag::not_supported, Tk::kw_auto);
      ok = false;
      return std::nullopt;
    }
    // [temp.param]: a structural type, including the supported flat aggregate profile.
    const bool class_parameter = !p.pack && s_->types().is_class(t) && !s_->types().is_dependent(t) &&
                                 s_->is_complete(t) && !questions().class_layout_uncertain(s_->types().class_of(t)) &&
                                 s_->templates().structural_class_parameter(t);
    if (!s_->types().is_integral(t) && !s_->types().is_enum(t) && !s_->types().is_pointer(t) &&
        !s_->types().is_reference(t) && !s_->types().is(t, Builtin::nullptr_t) &&
        !s_->types().is_dependent(t) && !class_parameter) {
      bool later = s_->types().is_class(t) || s_->types().is_floating(t);  // structural, not supported yet (floating: #317)
      s_->diag(at, later ? Diag::not_supported : Diag::invalid_template_parameter_type,
               s_->types().is_class(t)      ? Tk::kw_class
               : s_->types().is_floating(t) ? (s_->types().is(t, Builtin::float_) ? Tk::kw_float : Tk::kw_double)
                                            : Tk::kw_enum);
      ok = false;
      return std::nullopt;
    }
    if (d.named) p.name = d.name;
    p.kind = ast::TemplateArgKind::value;
    p.type = t;
    if (!p.pack && accept(Tk::equal)) {
      // A default template-argument is read as a value argument is ([temp.param]/16,
      // [temp.arg.nontype]), so a value-dependent one keeps its `VDep*` form.
      const u32 default_begin = this->index();
      const u32 lambdas = lambdas_parsed_;
      Ex e = template_argument_expression(/*replay_layout=*/false, t);
      const bool reference_placeholder = ast::lvalue_placeholder(p.placeholder);
      if (e.ok() && (reference_placeholder || (s_->types().is_reference(t) && !s_->types().rec(t).rvalue_ref))) {
        const auto written = template_reference_argument(e);
        const auto value = !written                ? std::nullopt
                           : reference_placeholder ? s_->templates().placeholder_value(*written, p.placeholder)
                                                   : s_->templates().converted_value(*written, t);
        if (!value) {
          s_->diag(e.begin, Diag::no_conversion, e.type(), t);
          ok = false;
          return std::nullopt;
        }
        p.has_default = 1;
        p.default_ = *value;
        return p;
      }
      // A placeholder parameter's default deduces its type as an argument does.
      QualType dt = t;
      if (p.placeholder != ast::Placeholder::none && e.ok()) dt = sema::Types::unqualified(s_->rvalue(e).type());
      // A value that does not depend on the parameters, for a parameter whose type does
      // (`enable_if_t<C<T>, int> = 0`, `T N = 0`), keeps its own type: it is converted once the
      // earlier arguments give the parameter its type ([temp.param]/16, [temp.arg.nontype]/1).
      else if (e.ok() && s_->types().is_dependent(t) && !s_->dependent(e) && !s_->types().is_class(e.type()))
        dt = sema::Types::unqualified(s_->rvalue(e).type());
      auto v = s_->types().is(dt, Builtin::bool_) ? negated_template_variable(e) : std::nullopt;
      bool deferred = false;
      const bool defer = defer_lambda_defaults && lambdas_parsed_ != lambdas;
      if (!v) v = template_value(e, dt, defer ? &deferred : nullptr);
      if (!v) {
        ok = false;
        return std::nullopt;
      }
      if (deferred) lambda_value_defaults_.push_back({index, {default_begin, this->index()}});
      p.has_default = 1;
      p.default_ = {ast::TemplateArgKind::value, s_->types().canonical(dt), *v};
    }
    return p;
  }

  // A template template parameter ([temp.param]/1): `template<…> class TT = X`, `template<…>
  // class... TTs`. Its own head is at the next depth, in scope only in that head.
  std::optional<ast::TemplateParamSema> template_template_parameter(ast::TemplateParamSema p, bool& ok) {
    auto outer_constraints = std::move(s_->head_constraints);
    bool head = template_head(u16(p.depth + 1), true, true);
    const u32 clause_at = pos();
    const bool clause = head && accept(Tk::kw_requires);
    if (clause) {
      const auto before = s_->diag_count();
      const auto constraint = constraint_expression(true, &p.type_constraint);
      head = !s_->has_error_since(before);
      if (constraint != ConstId::none) s_->head_constraints.push_back(constraint);
    }
    auto constraints = std::exchange(s_->head_constraints, std::move(outer_constraints));
    std::vector<ast::TemplateParamSema> inner = std::move(s_->template_scopes.back());
    s_->template_scopes.pop_back();
    if (!head) {
      ok = false;
      return std::nullopt;
    }
    // A replay can bind the concept before reading this head. Its written clause still names
    // the concept parameter even when the normalized constraint already names its argument.
    auto templates = s_->templates();
    const bool dependent = templates.concept_dependent_constraint(p.type_constraint) ||
                           std::ranges::any_of(constraints, [&](ConstId value) {
                             return templates.concept_dependent_constraint(value);
                           });
    if ((clause || !constraints.empty()) && (!dependent || s_->compatibility() != ast::Compatibility::clang)) {
      if (dependent) s_->diag(clause_at, Diag::concept_dependent_template_head);
      else s_->diag(clause_at, Diag::not_supported, Tk::kw_requires);  // [temp.arg.template]/3 (#271)
      ok = false;
      return std::nullopt;
    }
    p.concept_template = s_->compatibility() != ast::Compatibility::gcc && accept(Tk::kw_concept);
    if (!p.concept_template && !accept(Tk::kw_class) && !accept(Tk::kw_typename)) {
      expect(Tk::kw_class);
      ok = false;
      return std::nullopt;
    }
    p.kind = ast::TemplateArgKind::template_;
    p.params = s_->world().ins.intern_seq(std::span<const ast::TemplateParamSema>(inner));
    if (accept(Tk::ellipsis)) p.pack = 1;
    p.type = s_->types().template_param(p.depth, p.index, p.pack != 0);
    if (is(Tk::identifier)) {
      p.name = name_of(tok());
      bump();
    }
    if (!p.pack && accept(Tk::equal)) {
      const auto at = pos();
      auto a = template_name_argument();
      if (!a || p.concept_template != a->concept_template) {
        s_->diag(at, Diag::template_args_mismatch, p.name);
        ok = false;
        return std::nullopt;
      }
      p.has_default = 1;
      p.default_ = *a;
    }
    return p;
  }

  // The last token of a template-name alone ([temp.arg.template]/1): a class or alias template
  // or a template template parameter, followed by the argument's end.
  std::optional<u32> template_name_end_ahead() {
    u32 at = 0;
    std::optional<ast::TemplateArg> a = template_name_at(at);
    Tk k = kind(at + 1);
    if (a && (k == Tk::comma || k == Tk::greater || k == Tk::greatergreater || k == Tk::ellipsis)) return at;
    return std::nullopt;
  }
  // A template-name here, `X`, `N::X`, a class's member template `C::X` or `Q::template X`
  // ([temp.arg.template]/1, [temp.names]/4), as a template argument; `at` is its last token.
  std::optional<ast::TemplateArg> template_name_at(u32& at, bool checked = false) {
    at = 0;
    if (qualified_ahead()) {
      auto sc = checked ? committed_nested_name(0, at) : nested_name(0, at);
      if (!sc) return std::nullopt;
      const bool keyword = kind(at) == Tk::kw_template;
      if (keyword) ++at;
      if (kind(at) != Tk::identifier) return std::nullopt;
      NameId n = name_of(tok(at));
      if (sc->ns) return s_->template_name_arg(sc->ns, n);
      return s_->member_template_name_arg(*sc, n, keyword, checked ? std::optional{pos() + at} : std::nullopt);
    }
    if (is(Tk::identifier))
      return s_->template_name_arg(std::nullopt, name_of(tok()), checked ? std::optional{pos()} : std::nullopt);
    return std::nullopt;
  }
  // A template argument that is a template-name (`template_name_at`): none, with nothing read,
  // otherwise.
  std::optional<ast::TemplateArg> template_name_argument() {
    u32 at = 0;
    std::optional<ast::TemplateArg> a = template_name_at(at, /*checked=*/true);
    if (!a) return std::nullopt;
    for (u32 j = 0; j <= at; ++j) bump();
    return a;
  }

  // A type-constraint's concept here, before a parameter's name: `C T`, `C<…> T`, `N::C T`.
  // `name` is set to the offset of the concept's name.
  std::optional<ast::DeclSema> type_constraint_ahead(u32& name) {
    if (qualified_ahead()) {
      u32 next = 0;
      auto sc = nested_name(0, next);
      if (!sc || !sc->ns || kind(next) != Tk::identifier) return std::nullopt;
      name = next;
      return s_->namespace_template(*sc->ns, name_of(tok(next)), ast::DeclKind::concept_);
    }
    name = 0;
    if (!is(Tk::identifier)) return std::nullopt;
    Tk k = kind(1);
    if (k != Tk::identifier && k != Tk::less && k != Tk::ellipsis && k != Tk::comma && k != Tk::greater && k != Tk::equal)
      return std::nullopt;
    return s_->concept_named(name_of(tok()));
  }

  DeclSpec function_template_decl_specifiers(TypeAliasChecks& checks) {
    TypeAliasCheckScope aliases{*this, true, /*type_default=*/false};
    const GccSignatureScope spelling{*this};
    auto spec = decl_specifiers();
    checks = std::move(aliases.checks);
    return spec;
  }

  Declarator function_template_declarator(QualType base, bool typedef_) {
    const GccSignatureScope spelling{*this};
    auto declaration = declarator(base, false, typedef_);
    if (writing_gcc_template_signature_ && declaration.ok && declaration.function && !typedef_)
      declaration.type = retain_gcc_signature_transforms(declaration.type);
    return declaration;
  }

  // GCC keeps these transforms distinct in function template patterns. Their concrete
  // type is recovered by the same substitution that applies a dependent transform.
  QualType retain_gcc_signature_transforms(QualType type) {
    auto& in = s_->ins();
    const auto cv = ast::cv_of(type);
    const auto bare = ast::without_cv(type);
    if (in.types.is<ast::SWrittenTransform>(bare)) {
      const auto transform = in.types.get<ast::SWrittenTransform>(bare);
      return in.qualified(s_->types().transform(transform.trait, transform.operand), cv);
    }
    if (in.types.is<ast::TFunction>(bare)) {
      auto fn = in.types.get<ast::TFunction>(bare);
      fn.ret = retain_gcc_signature_transforms(fn.ret);
      auto params = in.seqs.elements(fn.params);
      for (QualType& p : params) p = retain_gcc_signature_transforms(p);
      fn.params = in.intern_seq(std::span<const QualType>(params));
      return in.intern_type(fn, cv);
    }
    if (in.types.is<ast::TPointer>(bare)) {
      auto pointer = in.types.get<ast::TPointer>(bare);
      pointer.pointee = retain_gcc_signature_transforms(pointer.pointee);
      return in.intern_type(pointer, cv);
    }
    if (in.types.is<ast::TLRef>(bare)) {
      auto reference = in.types.get<ast::TLRef>(bare);
      reference.referee = retain_gcc_signature_transforms(reference.referee);
      return in.intern_type(reference, cv);
    }
    if (in.types.is<ast::TRRef>(bare)) {
      auto reference = in.types.get<ast::TRRef>(bare);
      reference.referee = retain_gcc_signature_transforms(reference.referee);
      return in.intern_type(reference, cv);
    }
    if (in.types.is<ast::TArray>(bare)) {
      auto array = in.types.get<ast::TArray>(bare);
      array.elem = retain_gcc_signature_transforms(array.elem);
      return in.intern_type(array, cv);
    }
    if (in.types.is<ast::TMemberPtr>(bare)) {
      auto member = in.types.get<ast::TMemberPtr>(bare);
      member.member = retain_gcc_signature_transforms(member.member);
      return in.intern_type(member, cv);
    }
    return type;
  }

  std::optional<lex::TypeTrait> gcc_signature_transform(QualType type) {
    if (type == QualType{}) return std::nullopt;
    const auto rec = s_->types().rec(type);
    if (rec.kind == sema::TypeKind::transform) return lex::TypeTrait(rec.trait);
    if (auto trait = gcc_signature_transform(rec.inner)) return trait;
    if (auto trait = gcc_signature_transform(rec.member_owner)) return trait;
    for (QualType parameter : rec.params)
      if (auto trait = gcc_signature_transform(parameter)) return trait;
    auto argument_transform = [&](auto&& self, const ast::TemplateArg& argument) -> std::optional<lex::TypeTrait> {
      if (argument.kind == ast::TemplateArgKind::type) return gcc_signature_transform(argument.type);
      if (argument.kind == ast::TemplateArgKind::pack)
        for (const auto& element : s_->ins().seqs.elements(argument.elems))
          if (auto trait = self(self, element)) return trait;
      return std::nullopt;
    };
    const auto args = rec.kind == sema::TypeKind::class_ ? s_->world().entities.rec(rec.entity).args
                                                        : s_->ins().seqs.elements(rec.args);
    for (const auto& argument : args)
      if (auto trait = argument_transform(argument_transform, argument)) return trait;
    return std::nullopt;
  }

  struct GccSignatureScope {
    Parser& parser;
    bool saved;
    explicit GccSignatureScope(Parser& p, bool enabled = true)
        : parser(p), saved(std::exchange(p.writing_gcc_template_signature_,
                                        enabled && p.s_->compatibility() == ast::Compatibility::gcc)) {}
    ~GccSignatureScope() { parser.writing_gcc_template_signature_ = saved; }
  };
  bool writing_gcc_template_signature_ = false;

  // Attach the checks after parsing the function's declarator, once its return type is built.
  QualType function_with_return_alias_checks(QualType type, const TypeAliasChecks& checks) {
    const auto fn = s_->types().rec(type);
    const auto result = retain_type_alias_checks(fn.inner, checks, /*type_default=*/false);
    return s_->types().function(result, fn.params, fn.variadic, fn.linkage, fn.fn_cv, fn.fn_ref, fn.fn_noexcept);
  }

  // A type-id ([dcl.name]): a type-specifier-seq and an optional abstract declarator.
  // A placeholder is allowed only where `placeholder_ok` says (a trailing return type,
  // [dcl.spec.auto.general]/3): not in a template argument, a cast or an alias ([dcl.spec.auto.general]/6).
  std::optional<QualType> type_id(bool placeholder_ok = false, bool retain_alias_checks = false,
                                   bool allow_return_constraint = false) {
    const TemplateArgumentReplayScope initializer(*this, TemplateArgumentReplay::none, /*nested=*/true);
    TypeAliasCheckScope aliases{*this, retain_alias_checks, !type_alias_checks_ || type_alias_checks_->type_default};
    DeclSpec spec = decl_specifiers(/*in_type_id=*/true, nullptr, false, false, allow_return_constraint);
    if (!spec.ok) return std::nullopt;
    Declarator d = declarator(spec.type, true);
    if (!d.ok) return std::nullopt;
    if (d.named) {
      s_->diag(d.name_at, Diag::unexpected_identifier, d.name);
      return std::nullopt;
    }
    if (!placeholder_ok && s_->types().has_placeholder(d.type)) {
      s_->diag(spec.begin, Diag::auto_not_allowed);
      return std::nullopt;
    }
    // Keep alias checks on the finished type so a nondependent alias still participates in
    // parsing and lookup through the type it denotes. A nested type-id inside a pack expansion
    // retains its own checks in the expansion pattern.
    return retain_type_alias_checks(d.type, aliases.checks, aliases.type_default);
  }

  std::optional<QualType> trailing_return_type() {
    return type_id(/*placeholder_ok=*/true, /*retain_alias_checks=*/false, /*allow_return_constraint=*/true);
  }

  QualType retain_type_alias_checks(QualType type, const TypeAliasChecks& checks, bool type_default) {
    for (const auto& [entity, args] : checks | std::views::reverse)
      type = s_->types().deferred_alias(entity, args, type, type_default);
    return type;
  }

  // In a declaration's bool template argument or default, keep a chain of `!` over a dependent
  // bool variable template-id. Function bodies reparse the expression once its type and destination
  // are known, including when the destination is an integer parameter.
  std::optional<sema::ConstId> negated_template_variable(Ex e, bool structural = true) {
    if (body || !s_->dependent(e)) return std::nullopt;
    std::size_t negations = 0;
    for (;;) {
      while (auto paren = s_->as<ast::Paren>(e)) e.id = paren->operand.id;
      auto u = s_->as<ast::Unary>(e);
      if (!u || u->op != ast::UnaryOp::not_) break;
      ++negations;
      e.id = u->operand.id;
    }
    if (negations == 0) return std::nullopt;
    auto literal = s_->as<ast::Literal>(e);
    if (!literal || !s_->types().is(literal->info.type, Builtin::bool_)) return std::nullopt;
    return s_->templates().negated_variable_value(literal->value, negations, structural);
  }

  std::optional<sema::ConstId> conjunction_operand(Ex e) {
    if (!e.ok()) return std::nullopt;
    if (auto negated = negated_template_variable(e)) return negated;
    while (auto p = s_->as<ast::Paren>(e)) e.id = p->operand.id;
    auto literal = s_->as<ast::Literal>(e);
    if (!literal || !s_->types().is(literal->info.type, Builtin::bool_)) return std::nullopt;
    const auto value = literal->value;
    if (s_->ins().values.is<ast::VInt>(value) ||
        s_->ins().values.is<ast::VDepVariable>(value) || s_->ins().values.is<ast::VDepConcept>(value) ||
        (s_->ins().values.is<ast::VDepOp>(value) &&
         s_->ins().values.get<ast::VDepOp>(value).op == ast::DepOp::logical_and))
      return value;
    return std::nullopt;
  }

  // The value of a template argument for a non-type parameter of type `t`: a converted constant
  // expression ([temp.arg.nontype]/1). One that names a template parameter is value-dependent and
  // stays a `VDep*` value ([temp.dep.constexpr]).
  std::optional<sema::ConstId> template_value(Ex e, QualType t, bool* deferred_default = nullptr) {
    if (!e.ok()) return std::nullopt;
    const auto concrete_class = [&](QualType type) {
      return s_->types().is_class(type) && !s_->types().is_dependent(type);
    };
    const bool class_conversion = concrete_class(t) || concrete_class(e.type());
    Ex operand = e;
    while (auto p = s_->as<ast::Paren>(operand)) operand.id = p->operand.id;
    if (auto lit = s_->as<ast::Literal>(operand); lit && s_->ins().values.is_dependent(lit->value)) {
      if (s_->ins().values.is<ast::VDepOp>(lit->value) && !s_->types().is(t, Builtin::bool_) &&
          ast::is_predicate(s_->ins().values.get<ast::VDepOp>(lit->value).op)) {
        s_->diag(e.begin, Diag::not_supported, Tk::kw_template);
        return std::nullopt;
      }
      if (class_conversion) {
        auto value = s_->templates().converted_value({ast::TemplateArgKind::value, e.type(), lit->value}, t);
        if (value) return value->value;
        s_->diag(e.begin, Diag::no_conversion, e.type(), t);
        return std::nullopt;
      }
      return lit->value;
    }
    // A declaration needs the dependent expression's `VDep*` form (#88). An expression in a body
    // can usually wait for the body to be instantiated.
    if (s_->dependent(e)) {
      if (class_conversion) {
        s_->diag(e.begin, Diag::not_supported, Tk::kw_template);
        return std::nullopt;
      }
      constexpr u8 unavailable = sema::expr_flag::unrepresented_value | sema::expr_flag::deferred_decay_copy;
      if (body && !(e.info.flags & unavailable)) {
        // A local lambda's template default is needed for deduction before its call operator
        // is instantiated.
        if (const auto formed = recorded_dependent_value(e)) return formed->value;
        return s_->world().ins.intern_value(ast::VDepParam{sema::dependent_depth, 0});
      }
      // Class bases, type requirements, namespace alias templates and the ordinary member
      // aliases of a class template replay with their arguments bound ([temp.alias]/2). A
      // dependent value whose expression has no representation can wait until replay,
      // provided it contains no pack that an expansion needs to retain.
      const bool replayed = class_template_base || in_type_requirement_ || namespace_alias_type ||
                            replayed_member_alias_type || replayed_member_array_bound_;
      // A member array's bound is read outside any template argument's pattern.
      if (replayed && (replayed_member_array_bound_ || (!s_->pattern_names_pack() && !is(Tk::ellipsis)))) {
        // A layout query is represented, and a signature that names the alias mangles it with
        // its expression ([temp.alias]/2, [temp.over.link]/5, #2163). Concrete arguments still
        // replay it, which diagnoses an invalid query where it is written.
        if (!replayed_member_array_bound_)
          if (auto formed = recorded_dependent_value(e); formed && s_->ins().values.is<ast::VDepOp>(formed->value))
            if (const auto op = s_->ins().values.get<ast::VDepOp>(formed->value).op;
                op == ast::DepOp::sizeof_type || op == ast::DepOp::alignof_type || reading_array_bound_) {
              // So is an alias's array bound: dependent arguments substitute its operators and
              // the bound checks the value, concrete ones replay it (#1191).
              ++formed_layout_arguments_;
              return formed->value;
            }
        ++deferred_argument_checks_;
        return s_->world().ins.intern_value(ast::VDepParam{sema::dependent_depth, 0});
      }
      // An operator expression or a dependent qualified name keeps its `VDep*` form (#1748).
      if (auto formed = recorded_dependent_value(e)) return formed->value;
      // An atomic constraint is identified by its tokens and parameter mapping, and is read again
      // with its arguments bound when its satisfaction is checked ([temp.constr.atomic]/1-3):
      // any value-dependent argument in it can wait until then. Its written form, which a
      // symbol would carry, is then unknown.
      if (s_->in_constraint_atom() && !s_->pattern_names_pack() && !is(Tk::ellipsis)) {
        ++deferred_argument_checks_;
        ++deferred_atom_arguments_;
        return s_->world().ins.intern_value(ast::VDepParam{sema::dependent_depth, 0});
      }
      // Any other form, such as a member call `value<T>.f()`, in an initializer that each
      // specialization reads again, has its value there (#2133).
      if (replayed_initializer_ && !s_->pattern_names_pack() && !is(Tk::ellipsis)) {
        ++deferred_argument_checks_;
        return s_->world().ins.intern_value(ast::VDepParam{sema::dependent_depth, 0});
      }
      // `!is_ref_v<Inner>` with `Inner` a decltype-dependent type: kept as `is_ref_v<Inner>` is
      // (#2646). A class template's member declarations are read again with its arguments.
      if (auto negated = negated_template_variable(e, /*structural=*/false)) return *negated;
      if (deferred_default) {
        // Read a dependent lambda default again with the earlier arguments bound.
        *deferred_default = true;
        return s_->ins().intern_value(ast::VDepParam{sema::dependent_depth, 0});
      }
      s_->diag(e.begin, Diag::not_supported, Tk::kw_template);
      return std::nullopt;
    }
    const bool class_argument = s_->types().is_class(t);
    if (class_argument && (!s_->is_complete(t) || questions().class_layout_uncertain(s_->types().class_of(t)) ||
                           !s_->templates().structural_class_parameter(t))) {
      s_->diag(e.begin, Diag::not_supported, Tk::kw_class);
      return std::nullopt;
    }
    Ex c = s_->convert(e, t, e.begin);
    if (!c.ok()) return std::nullopt;
    sema::Evaluator evaluator(*s_, questions());
    sema::Evaluated v = class_argument ? evaluator.evaluate_initializer(c) : evaluator.evaluate(c);
    if (!v.value) {
      if (v.function_instantiation_failure) ++s_->diagnosed_constant_calls;
      if (!v.diagnosed_failure()) s_->diag(e.begin, Diag::not_constant, v.reason);
      return std::nullopt;
    }
    // Clang rejects direct immediate-function arguments. GCC permits those, but
    // rejects an aggregate argument whose constant value contains such an address.
    if ((s_->compatibility() == ast::Compatibility::clang ||
         (class_argument && s_->compatibility() == ast::Compatibility::gcc)) &&
        !s_->check_immediate_initializer(*v.value, e.begin)) return std::nullopt;
    if (class_argument) {
      const auto a = s_->templates().converted_value({ast::TemplateArgKind::value, t, *v.value}, t);
      if (!a) {
        s_->diag(e.begin, Diag::not_supported, Tk::kw_class);
        return std::nullopt;
      }
      return a->value;
    }
    return *v.value;
  }

  // Keep the address of a named static object available without requiring its value to be
  // constant. The evaluator follows reference names through to the object they designate.
  std::optional<ast::TemplateArg> template_reference_argument(Ex e) {
    if (!e.ok() || e.cat() != sema::ValueCategory::lvalue) return std::nullopt;
    Ex operand = e;
    while (auto p = s_->as<ast::Paren>(operand)) operand.id = p->operand.id;
    const auto type = s_->types().canonical(s_->types().lvalue_ref(e.type()));
    if (s_->dependent(e)) {
      if (const auto lvalue = s_->as<ast::Literal>(operand);
          lvalue && s_->ins().values.is<ast::VDepParam>(lvalue->value))
        return ast::TemplateArg{ast::TemplateArgKind::value, type, lvalue->value};
      return std::nullopt;
    }
    const auto name = s_->as<ast::DeclRef>(operand);
    if (!name || !questions().static_reference_target(name->entity)) return std::nullopt;
    ConstId address;
    if (!name->reference) {
      const auto entity = s_->ins().intern_value(ast::VEntity{name->entity});
      const auto path = s_->ins().intern_seq(std::span<const u32>{});
      address = s_->ins().intern_value(ast::VLvalue{entity, path, 0});
    } else {
      const auto evaluation = sema::Evaluator(*s_, questions()).evaluate_reference_initializer(e);
      if (!evaluation.value || !s_->ins().values.is<ast::VLvalue>(*evaluation.value)) return std::nullopt;
      const auto target = s_->ins().values.get<ast::VLvalue>(*evaluation.value);
      if (target.offset || s_->ins().seqs.size(target.path) || !s_->ins().values.is<ast::VEntity>(target.base))
        return std::nullopt;
      const auto referent = s_->ins().values.get<ast::VEntity>(target.base).entity;
      if (!questions().static_reference_target(referent)) return std::nullopt;
      address = *evaluation.value;
    }
    return ast::TemplateArg{ast::TemplateArgKind::value, type, address};
  }

  // [temp.arg.nontype]/1, [expr.const]/12: a template argument of class type for a parameter of
  // a non-class type is a converted constant expression through one of the class's conversion
  // functions ([over.match.conv]), which need not read the object ([expr.const]/10): `get<i>()`
  // with `i` a `std::integral_constant` parameter. The parameter is not known while a function
  // template-id's arguments are read, so the conversion is evaluated here when the class has
  // exactly one non-explicit, non-template conversion function to a scalar type. Its value, of
  // that type, is the argument's conversion alternative (`Templates::converted_value`).
  std::optional<ast::TemplateArg> class_conversion_alternative(Ex e) {
    sema::Types& types = s_->types();
    if (!e.ok() || s_->dependent(e) || !types.is_class(e.type()) || types.is_dependent(e.type()) ||
        !s_->is_complete(e.type()))
      return std::nullopt;
    const NameId name = s_->ins().names.intern(lex::conversion_function_name);
    std::optional<QualType> result;
    std::vector<EntityId> pending{types.class_of(e.type())};
    std::set<EntityId> visited;
    while (!pending.empty()) {
      const EntityId current = pending.back();
      pending.pop_back();
      if (!visited.insert(current).second) continue;
      const sema::ClassRec* record = s_->class_rec(current);
      if (!record) return std::nullopt;
      for (const auto& member : record->members) {
        if (member.name != name) continue;
        if (member.is_template) return std::nullopt;
        if (member.is_explicit) continue;
        const QualType r = types.canonical(sema::Types::unqualified(types.referee(types.rec(member.type).inner)));
        if (!types.is_scalar(r) || types.is_dependent(r)) continue;
        if (result && *result != r) return std::nullopt;
        result = r;
      }
      for (const auto& edge : record->bases) pending.push_back(edge.cls);
    }
    if (!result) return std::nullopt;
    const auto before = s_->diag_count();
    const auto diagnosed_calls = s_->diagnosed_constant_calls;
    Ex c = s_->convert(e, *result, e.begin);
    std::optional<ConstId> value;
    if (c.ok()) value = sema::Evaluator(*s_, questions()).evaluate(c).value;
    s_->truncate_diags(before);
    s_->diagnosed_constant_calls = diagnosed_calls;
    if (!value) return std::nullopt;
    return ast::TemplateArg{ast::TemplateArgKind::value, *result, *value};
  }

  std::optional<ast::TemplateArg> written_value_argument(Ex e, std::optional<ConstId> v = std::nullopt) {
    const auto reference = template_reference_argument(e);
    const auto conversion = v ? std::nullopt : class_conversion_alternative(e);
    const auto before_value = s_->diag_count();
    const auto diagnosed_calls = s_->diagnosed_constant_calls;
    QualType t = s_->builtin(Builtin::bool_);
    if (!v) t = reference ? ast::adjust_parameter(s_->ins(), e.type()) : sema::Types::unqualified(s_->rvalue(e).type());
    if (!v) v = template_value(e, t);
    if (!v && !conversion && (!reference || diagnosed_calls != s_->diagnosed_constant_calls)) return std::nullopt;
    if (!v) {
      s_->truncate_diags(before_value);
      s_->diagnosed_constant_calls = diagnosed_calls;
    }
    ast::TemplateArg result{ast::TemplateArgKind::value, s_->types().canonical(t), v.value_or(ConstId::none)};
    // The alternatives: the reference (or the value itself), then the class conversion's value.
    if (conversion) result.elems = s_->ins().intern_seq({reference.value_or(result), *conversion});
    else if (reference) result.elems = s_->ins().intern_seq({*reference});
    return result;
  }

  // A declaration's value-dependent template argument keeps its operators and dependent
  // qualified names as `VDep*` values ([temp.dep.constexpr], [temp.over.link]/5, #1748).
  // Keep a template parameter's default in a body too. Other body arguments are reparsed.
  bool recording_dependent_value() const {
    return (!body || in_value_template_default_) && in_template_value_argument_ &&
           *in_template_value_argument_ == s_->unevaluated;
  }
  // The `VDep*` form recorded for `e` or, for a literal, its own value, with `e`'s type.
  std::optional<ast::TemplateArg> recorded_dependent_value(Ex e) {
    if (!e.ok()) return std::nullopt;
    while (auto p = s_->as<ast::Paren>(e)) e.id = p->operand.id;
    if (const auto formed = dependent_values_.find(e.id); formed != dependent_values_.end()) {
      // A layout query is a `size_t` whatever its operand ([expr.sizeof]/6, [expr.alignof]/3).
      const auto& values = s_->ins().values;
      const bool sized = values.is<ast::VDepOp>(formed->second) &&
                         ast::returns_size_type(values.get<ast::VDepOp>(formed->second).op);
      const QualType type = sized ? s_->types().canonical(sema::Types::unqualified(e.type())) : s_->builtin(Builtin::dependent);
      return ast::TemplateArg{ast::TemplateArgKind::value, type, formed->second};
    }
    return std::nullopt;
  }
  std::optional<ast::TemplateArg> dependent_operand(Ex e) {
    if (auto formed = recorded_dependent_value(e)) return formed;
    while (auto p = s_->as<ast::Paren>(e)) e.id = p->operand.id;
    // A variable named beside a dependent operand is that variable, its declared type kept, as
    // the ABI names it (`L_Z <encoding> E`, §5.1.6) and as an operator may need its object.
    if (auto declaration = s_->as<ast::DeclRef>(e); declaration && !declaration->reference && !s_->dependent(e)) {
      const auto& entity = s_->world().entities.rec(declaration->entity);
      if (entity.kind == sema::EntityKind::variable && entity.templ == EntityId::none &&
          entity.linkage != ast::Linkage::none)
        return ast::TemplateArg{ast::TemplateArgKind::value, s_->types().canonical(e.type()),
                                s_->ins().intern_value(ast::VEntity{declaration->entity})};
    }
    const auto literal = s_->as<ast::Literal>(e);
    if (!literal || !s_->templates().structural_constant(literal->value)) return std::nullopt;
    const QualType type = s_->types().canonical(sema::Types::unqualified(e.type()));
    return ast::TemplateArg{ast::TemplateArgKind::value, type, literal->value};
  }
  // `formed_operand`: an operand has a recorded form, as `(void)Ip` does in `((void)Ip, N)...`,
  // although the comma's own value does not depend on it (#209).
  void record_dependent_operator(Ex result, ast::DepOp op, std::initializer_list<Ex> operands,
                                 bool formed_operand = false) {
    if (!recording_dependent_value() || !result.ok() || (!formed_operand && !s_->dependent(result))) return;
    std::vector<ast::TemplateArg> args;
    for (Ex operand : operands) {
      auto a = dependent_operand(operand);
      if (!a) return;
      args.push_back(*a);
    }
    dependent_values_.insert_or_assign(
        result.id, s_->ins().intern_value(ast::VDepOp{op, s_->ins().intern_seq(std::span<const ast::TemplateArg>(args))}));
  }
  // An unqualified static data member of the current instantiation whose value is dependent
  // ([temp.dep.constexpr]/2.3, #1775): the member named through its class, as `C::name` is.
  void record_current_instantiation_member(Ex result, NameId n) {
    if (!recording_dependent_value() || !result.ok() || !s_->dependent(result)) return;
    const auto ref = s_->as<ast::DeclRef>(result);
    if (!ref) return;
    const auto& member = s_->world().entities.rec(ref->entity);
    if (member.kind != sema::EntityKind::variable || member.scope == EntityId::none) return;
    const auto owner = s_->world().entities.rec(member.scope).kind;
    if (owner != sema::EntityKind::class_ && owner != sema::EntityKind::class_template) return;
    const QualType cls = s_->types().canonical(s_->types().class_type(member.scope));
    if (!s_->types().is_dependent(cls) || !templates_structural(cls)) return;
    dependent_values_.insert_or_assign(result.id, s_->ins().intern_value(ast::VDepMember{cls, n}));
  }
  // An unqualified static member function of the current instantiation, called: `rank()` in a
  // member's signature is `C::rank()` ([temp.dep.constexpr]/2, #2647).
  void record_current_instantiation_callee(Ex callee, NameId n) {
    if (!recording_dependent_value() || !callee.ok()) return;
    if (const auto cls = s_->current_instantiation_static_callee(callee); cls && templates_structural(*cls))
      dependent_values_.insert_or_assign(callee.id, s_->ins().intern_value(ast::VDepMember{*cls, n}));
  }
  // A call through a dependent qualified name (`Q::f(args…)`, #1855), as an operator `VDepOp`
  // whose first operand is the callee.
  void record_dependent_call(Ex result, Ex callee, std::span<const Ex> args) {
    if (!recording_dependent_value() || !result.ok() || !s_->dependent(result)) return;
    const auto formed = recorded_dependent_value(callee);
    if (!formed || !s_->ins().values.is<ast::VDepMember>(formed->value)) return;
    std::vector<ast::TemplateArg> operands{*formed};
    for (Ex arg : args) {
      auto a = dependent_operand(arg);
      if (!a) return;
      operands.push_back(*a);
    }
    dependent_values_.insert_or_assign(
        result.id, s_->ins().intern_value(ast::VDepOp{ast::DepOp::op_call, s_->ins().intern_seq(std::span<const ast::TemplateArg>(operands))}));
  }
  // An explicit type conversion `T(args…)`, `T{args…}` ([expr.type.conv], #2392) or
  // `static_cast<T>(e)`, as an operator `VDepOp` whose first operand is the type.
  // A cast to `void` has no value to depend on, but an enclosing comma expression still needs its
  // form (`((void)Ip, N)...`, #209): `void_operand` records it whenever its operand has one.
  void record_dependent_construction(Ex result, QualType t, std::span<const Ex> args, ast::DepOp op,
                                     bool void_operand = false) {
    if (!recording_dependent_value() || !result.ok() || (!void_operand && !s_->dependent(result))) return;
    std::vector<ast::TemplateArg> operands{ast::TemplateArg{ast::TemplateArgKind::type, s_->types().canonical(t), ConstId::none}};
    for (Ex arg : args) {
      auto a = dependent_operand(arg);
      if (!a) return;
      operands.push_back(*a);
    }
    dependent_values_.insert_or_assign(
        result.id, s_->ins().intern_value(ast::VDepOp{op, s_->ins().intern_seq(std::span<const ast::TemplateArg>(operands))}));
  }
  static ast::DepOp dependent_operator(ast::UnaryOp op) {
    using enum ast::UnaryOp;
    switch (op) {
    case plus: return ast::DepOp::op_plus;
    case minus: return ast::DepOp::op_minus;
    case not_: return ast::DepOp::op_not;
    case compl_: return ast::DepOp::op_compl;
    case deref: return ast::DepOp::op_deref;
    case address_of: return ast::DepOp::op_address;
    case pre_inc: return ast::DepOp::op_pre_inc;
    case pre_dec: return ast::DepOp::op_pre_dec;
    case post_inc: return ast::DepOp::op_post_inc;
    case post_dec: return ast::DepOp::op_post_dec;
    case real_part:
    case imag_part: break;
    }
    std::unreachable();
  }
  static std::optional<ast::DepOp> dependent_operator(sema::Sema::BinOp op) {
    using B = sema::Sema::BinOp;
    switch (op) {
    case B::mul: return ast::DepOp::op_mul;
    case B::div: return ast::DepOp::op_div;
    case B::rem: return ast::DepOp::op_rem;
    case B::add: return ast::DepOp::op_add;
    case B::sub: return ast::DepOp::op_sub;
    case B::shl: return ast::DepOp::op_shl;
    case B::shr: return ast::DepOp::op_shr;
    case B::lt: return ast::DepOp::op_lt;
    case B::gt: return ast::DepOp::op_gt;
    case B::le: return ast::DepOp::op_le;
    case B::ge: return ast::DepOp::op_ge;
    case B::eq: return ast::DepOp::op_eq;
    case B::ne: return ast::DepOp::op_ne;
    case B::spaceship: return ast::DepOp::op_spaceship;
    case B::bit_and: return ast::DepOp::op_bit_and;
    case B::bit_xor: return ast::DepOp::op_bit_xor;
    case B::bit_or: return ast::DepOp::op_bit_or;
    case B::logical_and: return ast::DepOp::op_and;
    case B::logical_or: return ast::DepOp::op_or;
    case B::arrow_star: return ast::DepOp::op_arrow_star;
    case B::comma: return ast::DepOp::op_comma;
    case B::dot_star: return std::nullopt;
    }
    std::unreachable();
  }
  static ast::DepOp dependent_operator(sema::Sema::AsgOp op) {
    using A = sema::Sema::AsgOp;
    switch (op) {
    case A::assign: return ast::DepOp::op_assign;
    case A::mul: return ast::DepOp::op_mul_assign;
    case A::div: return ast::DepOp::op_div_assign;
    case A::rem: return ast::DepOp::op_rem_assign;
    case A::add: return ast::DepOp::op_add_assign;
    case A::sub: return ast::DepOp::op_sub_assign;
    case A::shl: return ast::DepOp::op_shl_assign;
    case A::shr: return ast::DepOp::op_shr_assign;
    case A::bit_and: return ast::DepOp::op_and_assign;
    case A::bit_xor: return ast::DepOp::op_xor_assign;
    case A::bit_or: return ast::DepOp::op_or_assign;
    }
    std::unreachable();
  }

  // Read a value argument outside the destination context of any enclosing default argument,
  // or, with `default_type`, the default of a non-type template parameter of that type.
  Ex template_argument_expression(bool replay_layout, std::optional<QualType> default_type = std::nullopt) {
    const bool saved_default =
        std::exchange(in_integral_template_default_, default_type && s_->types().is_integral(*default_type));
    const bool saved_value_default = std::exchange(in_value_template_default_, default_type.has_value());
    const auto saved_value_argument = std::exchange(in_template_value_argument_, s_->unevaluated);
    const auto saved_layout = std::exchange(layout_argument_at_, std::nullopt);
    if (replay_layout) {
      u32 offset = 0;
      while (kind(offset) == Tk::l_paren) ++offset;
      if (kind(offset) == Tk::kw_alignof || kind(offset) == Tk::kw_sizeof) layout_argument_at_ = pos() + offset;
    }
    Ex e = conditional_expression();
    layout_argument_at_ = saved_layout;
    in_template_value_argument_ = saved_value_argument;
    in_value_template_default_ = saved_value_default;
    in_integral_template_default_ = saved_default;
    return e;
  }

  bool dependent_layout_argument(Ex e) {
    while (auto paren = s_->as<ast::Paren>(e)) e.id = paren->operand.id;
    auto lit = s_->as<ast::Literal>(e);
    if (!lit || !s_->ins().values.is<ast::VDepOp>(lit->value)) return false;
    const auto op = s_->ins().values.get<ast::VDepOp>(lit->value).op;
    return op == ast::DepOp::alignof_type || op == ast::DepOp::sizeof_type;
  }

  struct VariableArgumentReplay {
    std::vector<Ex> deferred;
    bool arithmetic = false;
  };

  // A template-argument-list ([temp.arg.general]) after a template-name, from its `<`. An argument
  // that can be a type-id is one ([temp.arg.general]/2).
  std::optional<std::vector<ast::TemplateArg>> template_argument_list(std::optional<u32>* replay_at = nullptr,
                                                                     bool* took_closer = nullptr, bool expand_empty = false,
                                                                     VariableArgumentReplay* replay = nullptr,
                                                                     bool retain_decltype = false,
                                                                     std::vector<sema::WrittenTemplateArgument>* written = nullptr) {
    // Any nested template-id must supply canonical arguments to its enclosing argument.
    const TemplateArgumentReplayScope initializer(*this, TemplateArgumentReplay::none, /*nested=*/true);
    if (took_closer) *took_closer = false;
    u32 begin = pos();
    u32 deferred = deferred_argument_checks_;
    if (!expect(Tk::less)) return std::nullopt;
    std::vector<ast::TemplateArg> args;
    bool ok = true;
    ++angle_;
    if (!is(Tk::greater) && !is(Tk::greatergreater)) {
      do {
        u32 arg_at = pos();
        const auto previous_size = args.size();
        std::size_t diags = s_->diag_count();
        struct Unframe {
          sema::Sema* s;
          decltype(s->hide_frames()) saved;
          bool on;
          ~Unframe() {
            if (on) s->restore_frames(std::move(saved));
          }
        } unframe{s_, {}, s_->in_expansion() && argument_expands()};
        if (unframe.on) unframe.saved = s_->hide_frames();
        // The recorded expansion reads its whole query once per element, and none for an empty pack.
        if (replay && s_->instantiating() && s_->expansion_at(arg_at)) {
          auto values = expandable([&] { return template_argument_expression(true); });
          for (Ex e : values) {
            if (!e.ok()) {
              ok = false;
              break;
            }
            auto argument = written_value_argument(e);
            if (!argument) {
              ok = false;
              break;
            }
            args.push_back(*argument);
          }
          continue;
        }
        // A type pattern a body's definition recorded, whose type does not name its packs: read
        // once per element (#1819).
        if (!replay && s_->instantiating() && s_->expansion_at(arg_at) && unrepresented_type_expansion()) {
          if (!expanded_type_argument(args)) ok = false;
          continue;
        }
        // A value pattern a body's definition recorded (`Js * 2...`): read once per element (#2648).
        if (!replay && body && s_->instantiating() && s_->expansion_at(arg_at)) {
          if (!expanded_value_argument(args)) ok = false;
          continue;
        }
        s_->begin_pattern();
        struct EndPattern {
          sema::Sema* s;
          u32 at;
          u32 ellipsis = 0;
          bool expanded = false;
          bool record = false;
          ~EndPattern() { s->end_pattern(expanded, at, ellipsis, record); }
        } end_pattern{s_, arg_at};
        // A brace or an integer literal in the initializer rules out an abstract declarator.
        // Other `auto(...)` spellings keep type-id precedence ([temp.arg.general]/2).
        std::optional<QualType> trial_type;
        std::vector<engine::Diagnostic> trial_diags;  // a failed type-id's, if the expression fails too
        const bool decay_copy = is(Tk::kw_auto) &&
                               (kind(1) == Tk::l_brace || (kind(1) == Tk::l_paren && kind(2) == Tk::int_lit));
        if (auto end = template_name_end_ahead()) {
          if (auto a = template_name_argument()) args.push_back(*a);
          else {
            for (u32 j = 0; j <= *end; ++j) bump();
            ok = false;
          }
        } else if (bool trial = false; !decay_copy && starts_type_id(/*template_argument=*/true, &trial) &&
                   (!trial || tentative_type_argument(trial_type, trial_diags))) {
          auto t = trial ? trial_type : template_type_argument();
          if (!t) ok = false;
          else {
            const auto type = writing_gcc_template_signature_ ? retain_gcc_signature_transforms(*t) : *t;
            const auto spelling = retain_decltype ? written_decltypes_.find(arg_at) : written_decltypes_.end();
            args.push_back({ast::TemplateArgKind::type, s_->types().canonical(type),
                            spelling == written_decltypes_.end() ? ConstId::none : spelling->second});
          }
        } else {
          const std::size_t expression_diags = s_->diag_count();
          Ex e = template_argument_expression(replay != nullptr);
          // Neither reading works: report the one the grammar prefers ([temp.arg.general]/2).
          if (!e.ok() && !trial_diags.empty()) {
            s_->truncate_diags(expression_diags);
            std::ranges::move(trial_diags, std::back_inserter(s_->diagnostics()));
          }
          if (e.ok()) {
            // Converted to its parameter's type when the template is known ([temp.arg.nontype]).
            auto v = negated_template_variable(e);
            end_pattern.record = replay && dependent_layout_argument(e);
            if (end_pattern.record) {
              ++dependent_layout_arguments_;
              replay->deferred.push_back(e);
            }
            if (replay && replay->arithmetic && (e.info.flags & sema::expr_flag::dependent_integral_arithmetic) &&
                !s_->pattern_names_pack() && !is(Tk::ellipsis)) {
              replay->deferred.push_back(e);
              // Positional and type checking only. No constant is available until replay.
              const QualType t = v ? s_->builtin(Builtin::bool_) : sema::Types::unqualified(s_->rvalue(e).type());
              args.push_back({ast::TemplateArgKind::value, s_->types().canonical(t), sema::ConstId::none});
            } else {
              if (auto argument = written_value_argument(e, v)) args.push_back(*argument);
              else ok = false;
            }
          } else {
            ok = false;
          }
        }
        // `pattern...`: a pack expansion ([temp.variadic]/5), expanded where its packs are bound.
        if (ok && is(Tk::ellipsis)) {
          u32 at = pos();
          bump();
          if (!s_->names_pack(args.back())) {
            if (auto placeholder = unrepresented_pattern(args.back())) {
              // The body is read again for each specialization, which reads this pattern once per
              // element of the packs recorded here.
              args.back() = s_->templates().expansion_of(*placeholder);
              end_pattern.expanded = end_pattern.record = true;
              end_pattern.ellipsis = at;
            } else {
              s_->diag(at, Diag::expansion_without_pack);
              ok = false;
            }
          } else {
            args.back() = s_->templates().expansion_of(args.back());
            end_pattern.expanded = true;
            end_pattern.ellipsis = at;
          }
        }
        // Substitution stops at the first failure ([temp.deduct.general]). A later argument may
        // instantiate another template and produce a hard error even during candidate matching.
        if (substituting_partial_arguments && (!ok || s_->has_error_since(diags))) {
          --angle_;
          return std::nullopt;
        }
        if (written && args.size() == previous_size + 1) written->push_back({arg_at, pos()});
      } while (accept(Tk::comma));
    }
    if (ok) {
      bool failed = false;
      if (auto xs = s_->expand_bound(args, expand_empty, &failed, begin)) {
        args = *xs;
        // Expansion can replace or reorder the arguments relative to the written tokens.
        if (written) written->clear();
      } else if (failed) ok = false;
    }
    --angle_;
    // [temp.names]/4: `>>` closes this list and the enclosing one.
    if (is(Tk::greatergreater) && !half_) half_ = true;
    else if (!expect(Tk::greater)) return std::nullopt;
    if (took_closer) *took_closer = true;
    if (!ok) return std::nullopt;
    if (written && written->size() != args.size()) written->clear();
    if (replay_at && deferred != deferred_argument_checks_) *replay_at = begin;
    return args;
  }
  // [temp.variadic]/5: a type pattern whose packs appear only in an expression its type does not
  // keep (`decltype(get<I>(u))...`, `decltype(I)...`, #1819; `decltype(s)...` of a function
  // parameter pack `s`, #2576). In a function body, which each specialization reads again, the
  // pattern is a dependent placeholder that names the first such pack, for a function parameter
  // pack a template parameter pack its type expands; the expansion is recorded, and
  // `expanded_type_argument` reads it per element.
  // A value pattern in a body other than the bare pack (`Js * 2...`, #2648) has no value in the
  // definition: its placeholder is the pack's own parameter, with the argument's type.
  std::optional<ast::TemplateArg> unrepresented_pattern(const ast::TemplateArg& a) {
    const bool value = a.kind == ast::TemplateArgKind::value && body;
    if (!value && (!(body || replayed_member_alias_type) || a.kind != ast::TemplateArgKind::type)) return std::nullopt;
    for (const sema::PackRef& r : s_->pattern_packs()) {
      const auto pack = r.fn == NameId{} ? std::optional(r) : s_->function_pack_template_pack(r.fn);
      if (!pack) continue;
      const auto param = s_->ins().intern_value(ast::VDepParam{pack->depth, pack->index});
      if (value) return ast::TemplateArg{ast::TemplateArgKind::value, a.type, param};
      return s_->templates().type_arg(s_->types().decltype_of_value(param));
    }
    return std::nullopt;
  }
  // At an instantiation: whether the recorded expansion here is a type argument's.
  bool unrepresented_type_expansion() {
    bool trial = false;
    return starts_type_id(/*template_argument=*/true, &trial) && !trial;
  }
  bool expanded_type_argument(std::vector<ast::TemplateArg>& args) {
    const u32 begin = pos();
    const sema::Expansion e = *s_->expansion_at(begin);
    const std::size_t before = s_->diag_count();
    auto n = s_->expansion_length(e, begin);
    if (!n) {
      if (s_->diag_count() != before) return false;  // packs of different lengths
      // A pack an enclosing template binds: the expansion stays dependent.
      s_->begin_pattern();
      auto t = template_type_argument();
      const auto pattern = t ? unrepresented_pattern(s_->templates().type_arg(*t)) : std::nullopt;
      s_->end_pattern(true, begin, e.end);
      if (!t || !accept(Tk::ellipsis)) return false;
      args.push_back(s_->templates().expansion_of(pattern ? *pattern : s_->templates().type_arg(*t)));
      return true;
    }
    for (std::size_t i = 0; i < *n; ++i) {
      i_ = begin_ + begin;
      s_->begin_pattern();
      s_->push_frame(e.packs, u32(i));
      auto t = template_type_argument();
      s_->pop_frame();
      s_->end_element(e.packs);
      if (!t) return false;
      args.push_back(s_->templates().type_arg(s_->types().canonical(*t)));
    }
    i_ = begin_ + e.end;
    return expect(Tk::ellipsis);
  }
  // A recorded value expansion: each element's value, converted to its parameter's type when the
  // template is known. A pack an enclosing template binds leaves the expansion dependent, as the
  // definition's placeholder.
  bool expanded_value_argument(std::vector<ast::TemplateArg>& args) {
    const u32 begin = pos();
    const sema::Expansion e = *s_->expansion_at(begin);
    bool unexpanded = false;
    const auto values = expandable([&] { return template_argument_expression(true); }, nullptr, &unexpanded);
    for (Ex v : values) {
      if (!v.ok()) return false;
      const QualType type = s_->types().canonical(sema::Types::unqualified(s_->rvalue(v).type()));
      if (unexpanded) {
        std::optional<sema::PackRef> pack;
        for (const sema::PackRef& r : e.packs)
          if ((pack = r.fn == NameId{} ? std::optional(r) : s_->function_pack_template_pack(r.fn))) break;
        if (!pack) return false;
        args.push_back(s_->templates().expansion_of(
            {ast::TemplateArgKind::value, type, s_->ins().intern_value(ast::VDepParam{pack->depth, pack->index})}));
        continue;
      }
      auto value = template_value(v, type);
      if (!value) return false;
      args.push_back({ast::TemplateArgKind::value, type, *value});
    }
    return true;
  }
  static bool ends_template_argument(Tk k) {
    return k == Tk::comma || k == Tk::greater || k == Tk::greatergreater || k == Tk::ellipsis;
  }
  // A template argument `T(…)`, with T a simple-type-specifier (`int`, a typedef-name, `N::C`), is
  // a type-id only if it can be one ([temp.arg.general]/2): a function type, whose parentheses
  // hold a parameter-declaration-clause or a grouped declarator and are followed by the
  // declarator's suffixes or the argument's end. Otherwise it is a functional cast
  // ([expr.type.conv]): `bool(T::value) || x`, `int(3) + 1`, `U(3)`, `bool(N)`. `open` is the
  // offset of the `(`. When the tokens allow both, `*trial` is set: only a tentative parse can
  // tell (`int(&)[3]` from `bool(&g)`, `bool(S)` from `bool(S{})`).
  bool function_type_argument_ahead(u32 open, bool* trial) {
    const sema::Sema::LookaheadPacks packs{*s_};
    const u32 close = past_parentheses(open);
    switch (kind(close)) {
    case Tk::comma: case Tk::greater: case Tk::greatergreater: case Tk::ellipsis: case Tk::l_paren:
    case Tk::l_square: case Tk::kw_const: case Tk::kw_volatile: case Tk::kw_noexcept: case Tk::arrow:
      break;
    case Tk::amp: case Tk::ampamp: {
      // [dcl.fct]: A ref-qualifier can precede an exception specification. Check its end:
      // `bool() && noexcept(0) && true` is a value argument.
      u32 suffix_end = close + 1;
      if (kind(suffix_end) == Tk::kw_noexcept) {
        ++suffix_end;
        if (kind(suffix_end) == Tk::l_paren) suffix_end = past_parentheses(suffix_end);
      }
      if (!ends_template_argument(kind(suffix_end))) return false;
      break;
    }
    default:
      return false;
    }
    const u32 first = open + 1;
    const Tk inner = kind(first);
    // `()`, `(...)`: only a parameter-declaration-clause.
    if (inner == Tk::r_paren || inner == Tk::ellipsis) return true;
    if (trial) *trial = true;
    // A ptr-operator, a grouped declarator or a parameter's attributes ([dcl.fct]/3).
    if (inner == Tk::star || inner == Tk::amp || inner == Tk::ampamp || inner == Tk::caret || inner == Tk::l_paren ||
        member_pointer_star(first) || past_attributes(first) != first)
      return true;
    // A name starts a parameter only if it names a type; a member of a dependent class does so
    // only after `typename` here ([temp.res.general]/4).
    const u32 saved = std::exchange(i_, i_ + first);
    const bool saved_half = qualified_half_;
    const bool parameter = starts_type_id();
    qualified_half_ = saved_half;
    i_ = saved;
    return parameter;
  }

  // The offset past `typename nested-name-specifier [template] name [<args>]` at the current
  // token ([temp.res.general]), read by tokens alone.
  u32 past_typename_specifier() {
    u32 j = 1;
    if (kind(j) == Tk::coloncolon) ++j;
    for (;;) {
      if (kind(j) == Tk::kw_template) ++j;
      if (kind(j) == Tk::kw_decltype && kind(j + 1) == Tk::l_paren) j = past_parentheses(j + 1);
      else if (kind(j) == Tk::identifier) j = kind(j + 1) == Tk::less ? past_template_args(j + 1) : j + 1;
      else return j;
      if (kind(j) != Tk::coloncolon) return j;
      ++j;
    }
  }

  // Whether a type-id can start here. As a template argument (`template_argument`), `*trial` is
  // set when the text may also be an expression and only a tentative parse can tell
  // ([dcl.ambig.res]/2, `tentative_type_argument`).
  bool starts_type_id(bool template_argument = false, bool* trial = nullptr) {
    if (bitint_ahead() || complex_ahead()) return true;
    if (transform_trait_ahead()) return true;
    if (template_argument && (simple_type_keyword(kind()) || (is(Tk::kw_decltype) && kind(1) == Tk::l_paren))) {
      const u32 next = is(Tk::kw_decltype) ? past_parentheses(1) : 1;
      if (kind(next) == Tk::l_brace) return false;
      if (kind(next) == Tk::l_paren) return function_type_argument_ahead(next, trial);
    }
    // `typename N::T{1}` and `typename N::T(2)` are functional casts too ([expr.type.conv]/1).
    if (template_argument && is(Tk::kw_typename)) {
      const u32 next = past_typename_specifier();
      if (kind(next) == Tk::l_brace) return false;
      if (kind(next) == Tk::l_paren) return function_type_argument_ahead(next, trial);
    }
    if (starts_decl_specifier(kind()) && !decltype_qualifier_ahead()) return !is(Tk::kw_static) && !is(Tk::kw_extern);
    // `X<args>::m` is a type only when m is: the nested name first. A member of a dependent class
    // is a type only after `typename` ([temp.res.general]/4).
    if (qualified_type_ahead()) {
      bool failed_qualifier = false;
      bool terminal_template_id = false;
      bool dependent_member = false;
      auto q = qualified_type(0, /*checked=*/false, /*type_only=*/false,
                              template_argument ? &failed_qualifier : nullptr, &terminal_template_id,
                              template_argument, /*conversion=*/false, &dependent_member);
      if (failed_qualifier) return true;  // let the committed parse diagnose the qualifier
      // A terminal namespace type-template-id can expand to a dependent member type, and still
      // names a type: `sizeof(n::R_t<T>)` ([temp.alias], [dcl.ambig.res]/2). Outside a template
      // argument, `(T::template v<int>) * x` names a member of a dependent class, which is not a
      // type without `typename` ([temp.res.general]/4).
      const bool names_type = terminal_template_id && (template_argument || !dependent_member);
      if (!q || (template_argument && kind(q->second) == Tk::l_brace) ||
          (!names_type && s_->types().kind(q->first) == sema::TypeKind::dep_name))
        return false;
      return !template_argument || kind(q->second) != Tk::l_paren || function_type_argument_ahead(q->second, trial);
    }
    if (is(Tk::identifier) && kind(1) == Tk::less && s_->names_type_template(name_of(tok()))) {
      if (!template_argument) return true;
      const u32 next = past_template_args(1);
      return kind(next) != Tk::l_paren || function_type_argument_ahead(next, trial);
    }
    if (is(Tk::identifier) && kind(1) == Tk::ellipsis && kind(2) == Tk::l_square) {
      auto after = pack_index_type_ahead();
      if (!after) return false;
      if (!template_argument) return true;
      return kind(*after) != Tk::l_brace && (kind(*after) != Tk::l_paren || function_type_argument_ahead(*after, trial));
    }
    if (!is(Tk::identifier) || kind(1) == Tk::coloncolon || !s_->class_name(name_of(tok()))) return false;
    if (!template_argument) return true;
    return kind(1) != Tk::l_brace && (kind(1) != Tk::l_paren || function_type_argument_ahead(1, trial));
  }

  // [dcl.ambig.res]/2: a template argument that may be a type-id or an expression is a type-id
  // if it parses as one up to the argument's end, with no syntax error. The choice is syntactic:
  // an ill-formed type-id such as `P(P(p))[1]` (a function returning an array) stays one, with
  // its diagnostics, in `t`. Otherwise nothing is read, and the diagnostics move to `failed`:
  // `bool(&g)`, `int((n))`, `bool(S{})` and `U(3)` are expressions ([expr.type.conv]).
  bool tentative_type_argument(std::optional<QualType>& t, std::vector<engine::Diagnostic>& failed) {
    const u32 back = i_;
    const std::size_t diags = s_->diag_count();
    const int saved_angle = angle_;
    const bool saved_half = half_, saved_qualified_half = qualified_half_;
    const std::array counters{&deferred_argument_checks_, &deferred_immediate_calls_, &deferred_class_immediate_calls_,
                              &deferred_rank_checks_, &deferred_qualified_type_arguments_,
                              &deferred_alias_type_arguments_, &alias_constraint_failures_, &dependent_layout_arguments_,
                              &deferred_atom_arguments_, &formed_layout_arguments_};
    std::array<u32, counters.size()> counts;
    std::ranges::transform(counters, counts.begin(), [](const u32* c) { return *c; });
    const std::size_t alias_checks = type_alias_checks_ ? type_alias_checks_->checks.size() : 0;
    t = template_type_argument();
    if (ends_template_argument(kind()) && !s_->has_syntax_error_since(diags)) return true;
    t.reset();
    auto& all = s_->diagnostics();
    failed.assign(std::make_move_iterator(all.begin() + diags), std::make_move_iterator(all.end()));
    s_->truncate_diags(diags);
    i_ = back;
    angle_ = saved_angle;
    half_ = saved_half;
    qualified_half_ = saved_qualified_half;
    for (std::size_t c = 0; c < counters.size(); ++c) *counters[c] = counts[c];
    if (type_alias_checks_) type_alias_checks_->checks.resize(alias_checks);
    return false;
  }
  std::optional<QualType> template_type_argument() {
    const bool saved_type_argument = std::exchange(in_template_type_argument_, true);
    auto t = type_id(/*placeholder_ok=*/false,
                     /*retain_alias_checks=*/type_alias_checks_ && argument_expands());
    in_template_type_argument_ = saved_type_argument;
    return t;
  }

  // The language linkage function types get: from an enclosing linkage-specification.
  void set_linkage(LangLinkage l) { linkage_ = l; }
  LangLinkage linkage() const { return linkage_; }

  // ------------------------------------------------------------ pack expansions ([temp.variadic])

  // An operand that may be the pattern of a pack expansion `pattern...` ([temp.variadic]/5);
  // `read` reads one. In a definition the expansion is recorded and is one dependent operand; in
  // an instantiation its pattern is read once for each element, with the packs it names bound
  // to that element (ast.md §6.4). `*unexpanded` is set when the expansion stays one dependent
  // operand, so the number of operands is not known yet. Init-capture packs put their
  // ellipsis before the pattern instead of after it ([temp.variadic]/5).
  template <class F>
  std::vector<Ex> expandable(F read, bool* written_expansion = nullptr, bool* unexpanded = nullptr,
                             std::optional<u32> prefix_ellipsis = std::nullopt) {
    u32 begin = pos();
    if (const sema::Expansion* x = s_->expansion_at(begin)) {
      if (written_expansion) *written_expansion = true;
      sema::Expansion e = *x;
      const std::size_t before = s_->diag_count();
      auto n = s_->expansion_length(e, begin);
      std::vector<Ex> out;
      if (!n && s_->diag_count() != before) {  // packs of different lengths, diagnosed: no operand
        i_ = begin_ + e.end;
        if (!prefix_ellipsis) expect(Tk::ellipsis);
        out.push_back({NodeId::none, begin, pos()});
        return out;
      }
      if (!n) {
        // A pack not bound yet (an enclosing template's): the expansion stays dependent.
        if (unexpanded) *unexpanded = true;
        s_->begin_pattern();
        Ex p = read();
        s_->end_pattern(true, begin, e.end);
        if (!prefix_ellipsis) accept(Tk::ellipsis);
        out.push_back(s_->dependent_node({p}, begin, pos()));
        record_written_expansion(out.back(), p);
        return out;
      }
      for (std::size_t i = 0; i < *n; ++i) {
        i_ = begin_ + begin;
        s_->begin_pattern();
        s_->push_frame(e.packs, u32(i));
        out.push_back(read());
        s_->pop_frame();
        s_->end_element(e.packs);
      }
      i_ = begin_ + e.end;
      if (!prefix_ellipsis) expect(Tk::ellipsis);
      return out;
    }
    s_->begin_pattern();
    Ex p = read();
    if (prefix_ellipsis || is(Tk::ellipsis)) {
      if (written_expansion) *written_expansion = true;
      if (unexpanded) *unexpanded = true;
      u32 end = pos();
      if (!prefix_ellipsis) bump();
      if (s_->end_pattern(true, begin, end).empty())
        s_->diag(prefix_ellipsis.value_or(end), Diag::expansion_without_pack);
      const Ex expansion = s_->dependent_node({p}, begin, pos());
      record_written_expansion(expansion, p);
      return {expansion};
    }
    s_->end_pattern(false, begin, 0);
    return {p};
  }
  // A pack expansion `pattern...` as written, for a dependent operand's ABI spelling (#1115).
  void record_written_expansion(Ex expansion, Ex pattern) {
    if (!writing_constraint_atom_ || !expansion.ok() || !pattern.ok()) return;
    const ConstId written = written_atom(pattern);
    if (written == ConstId::none) return;
    written_operators_.insert_or_assign(expansion.id, s_->ins().intern_value(ast::VDepExpansion{written}));
  }

  // ------------------------------------------------------------ constraints ([temp.constr])

  // The fingerprint of a clause's tokens with each template parameter as its position: equal for
  // equivalent clauses of redeclarations ([temp.over.link]/5, as tokens, not as expressions).
  // A parameter at `clause_depth_base` or deeper counts from it: a friend template's clause in a
  // class template, as the namespace's declaration of the template has it.
  u16 clause_depth_base = 0;
  // Whether a clause read in the current `ClauseDepthScope` named a parameter below its base: an
  // enclosing template's ([temp.friend]/9).
  bool clause_named_outer = false;
  struct ClauseDepthScope {
    Parser& p;
    u16 saved;
    ClauseDepthScope(Parser& parser, u16 base) : p(parser), saved(std::exchange(parser.clause_depth_base, base)) {
      p.clause_named_outer = false;
    }
    ClauseDepthScope(const ClauseDepthScope&) = delete;
    ClauseDepthScope& operator=(const ClauseDepthScope&) = delete;
    ~ClauseDepthScope() { p.clause_depth_base = saved; }
  };
  sema::Fp128 clause_fp(u32 begin, u32 end) {
    sema::Fp128 f = ast::seed("ycxx.parse.clause");
    for (u32 j = begin_ + begin; j < begin_ + end; ++j) {
      const lex::Tok& t = r_->tokens[j];
      if (t.kind == Tk::identifier) {
        NameId n = name_of(t);
        if (const ast::TemplateParamSema* p = s_->template_param(n)) {
          const bool outer = p->depth < clause_depth_base;
          clause_named_outer |= outer;
          f = ast::mix(ast::mix(ast::mix(f, u64(outer ? 0xA12 : 0xA11)), u64(outer ? p->depth : p->depth - clause_depth_base)),
                       u64(p->index));
          continue;
        }
      }
      f = ast::mix(f, std::to_underlying(t.kind));
      std::string_view sp = r_->spelling(t);
      f = ast::mix(f, s_->ins().names.fp(s_->ins().names.intern(sp)));
    }
    return f;
  }

  // A constraint-expression read into its normal form ([temp.constr.normal]): `||`, `&&`,
  // parentheses and concept-ids decompose; any other operand is an atomic constraint. With
  // `primaries` (a requires-clause, [temp.pre]/9) operands are primary-expressions; otherwise (a
  // concept's definition) they are what binds tighter than `&&`.
  sema::ConstId trailing_function_constraint(std::span<const Param> params, sema::ConstId& written) {
    auto saved = std::exchange(written_function_parameters_, {});
    auto saved_packs = std::exchange(written_function_packs_, {});
    auto saved_decltypes = std::exchange(written_decltypes_, {});
    s_->push_scope();
    for (std::size_t i = 0; i < params.size(); ++i) {
      const auto& p = params[i];
      if (p.name == s_->no_name()) continue;
      const auto local = s_->declare_local(p.name, p.type, sema::local_flag::parameter, p.at, false);
      const ast::VDepFnParam reference{0, u16(i), u8(ast::cv_of(p.type))};
      written_function_parameters_.emplace(local, reference);
      if (s_->types().kind(p.type) == sema::TypeKind::pack_expansion)
        written_function_packs_.emplace(p.name, reference);
    }
    const auto result = constraint_expression(true, &written);
    s_->pop_scope();
    written_function_parameters_ = std::move(saved);
    written_function_packs_ = std::move(saved_packs);
    written_decltypes_ = std::move(saved_decltypes);
    return result;
  }

  sema::ConstId constraint_expression(bool primaries, sema::ConstId* written = nullptr, bool lambda_head = false) {
    sema::ConstId l = constraint_conjunction(primaries, written, lambda_head);
    while (is(Tk::pipepipe)) {
      bump();
      sema::ConstId rhs = sema::ConstId::none;
      l = s_->templates().constraint_op(1, l, constraint_conjunction(primaries, written ? &rhs : nullptr, lambda_head));
      if (written) *written = written_constraint_op(1, *written, rhs);
    }
    return l;
  }
  sema::ConstId constraint_conjunction(bool primaries, sema::ConstId* written, bool lambda_head) {
    sema::ConstId l = constraint_operand(primaries, written, lambda_head);
    while (is(Tk::ampamp)) {
      bump();
      sema::ConstId rhs = sema::ConstId::none;
      l = s_->templates().constraint_op(0, l, constraint_operand(primaries, written ? &rhs : nullptr, lambda_head));
      if (written) *written = written_constraint_op(0, *written, rhs);
    }
    return l;
  }
  sema::ConstId written_constraint_op(u8 op, sema::ConstId left, sema::ConstId right) {
    if (left == sema::ConstId::none || right == sema::ConstId::none) return sema::ConstId::none;
    const std::array operands{left, right};
    return s_->ins().intern_value(ast::VConstraint{op, s_->ins().intern_seq(std::span<const sema::ConstId>(operands))});
  }
  sema::ConstId written_concept(const ast::DeclSema& c, std::span<const ast::TemplateArg> args,
                                bool qualified = false, bool global = false) {
    return s_->ins().intern_value(ast::VDepConcept{c.entity, s_->ins().intern_seq(args), qualified, global});
  }
  Ex written_concept_expression(const ast::DeclSema& c, std::span<const ast::TemplateArg> args,
                                u32 begin, bool qualified, bool global,
                                std::span<const sema::WrittenTemplateArgument> written) {
    auto full = s_->template_arguments(c, args, begin, pos(), written);
    if (!full) return {NodeId::none, begin, pos()};
    if (s_->compatibility() == ast::Compatibility::gcc) args = *full;
    return s_->literal(s_->builtin(Builtin::bool_), written_concept(c, args, qualified, global),
                       ast::ValueCategory::prvalue, begin, pos());
  }
  sema::ConstId written_atom(Ex e) {
    if (const auto operand = written_operators_.find(e.id); operand != written_operators_.end()) return operand->second;
    if (writing_constraint_atom_) {
      if (auto closure = s_->as<ast::Lambda>(e)) return s_->ins().intern_value(ast::VWrittenLambda{closure->closure});
      if (s_->as<ast::This>(e)) return s_->ins().intern_value(ast::VWrittenThis{});
    }
    if (auto local = s_->as<ast::LocalRef>(e)) {
      const auto parameter = written_requires_parameters_.find(local->local);
      if (parameter != written_requires_parameters_.end()) return s_->ins().intern_value(parameter->second);
      const auto fn_parameter = written_function_parameters_.find(local->local);
      if (fn_parameter != written_function_parameters_.end()) return s_->ins().intern_value(fn_parameter->second);
    }
    // A function parameter pack named in an expansion's pattern (#1115).
    if (e.width() == 1 && s_->as<ast::Dependent>(e) && r_->tokens[begin_ + e.begin].kind == Tk::identifier)
      if (const auto pack = written_function_packs_.find(name_of(r_->tokens[begin_ + e.begin]));
          pack != written_function_packs_.end() && s_->is_function_pack_pattern(pack->first))
        return s_->ins().intern_value(pack->second);
    if (auto p = s_->as<ast::Paren>(e)) {
      e.id = p->operand.id;
      return written_atom(e);
    }
    if (auto u = s_->as<ast::Unary>(e); u && u->op == ast::UnaryOp::not_) {
      e.id = u->operand.id;
      const auto operand = written_atom(e);
      if (operand == sema::ConstId::none) return operand;
      const std::array args{ast::TemplateArg{ast::TemplateArgKind::value, s_->builtin(Builtin::bool_), operand}};
      return s_->ins().intern_value(ast::VDepOp{ast::DepOp::logical_not,
                                                  s_->ins().intern_seq(std::span<const ast::TemplateArg>(args))});
    }
    if (auto literal = s_->as<ast::Literal>(e)) {
      if (writing_pack_index_ && s_->types().is_enum(e.type()) && s_->ins().values.is<ast::VInt>(literal->value)) {
        const QualType type = ast::without_cv(s_->types().canonical(e.type()));
        return s_->ins().intern_value(ast::VInt{type, ast::int_bits(s_->ins(), literal->value)});
      }
      return literal->value;
    }
    if (writing_pack_index_ || writing_constraint_atom_) {
      if (auto declaration = s_->as<ast::DeclRef>(e); declaration && !declaration->reference) {
        const auto& entity = s_->world().entities.rec(declaration->entity);
        if (entity.kind == sema::EntityKind::variable && entity.templ == EntityId::none &&
            entity.linkage != ast::Linkage::none)
          return s_->ins().intern_value(ast::VEntity{declaration->entity});
      }
    }
    return sema::ConstId::none;
  }
  void record_written_trait(Ex result, lex::TypeTrait trait, NameId name, std::span<const QualType> types) {
    if (!result.ok() || !writing_constraint_atom_) return;
    using enum lex::TypeTrait;
    const bool primary_gcc = trait == is_same || trait == is_class || trait == is_convertible ||
                             trait == is_constructible || trait == is_trivially_copyable;
    written_operators_.insert_or_assign(result.id, s_->ins().intern_value(
        ast::VWrittenTrait{name, s_->ins().intern_seq(types), primary_gcc}));
  }

  // A member named without an object in a member function's trailing return type is written as
  // `(*this).name`, `dt de fpT <name>` ([expr.prim.id.general]/2, Itanium C++ ABI §5.1.6; #2181).
  bool record_implicit_member(Ex result, NameId name) {
    if (!writing_constraint_atom_ || !result.ok() || !s_->this_type) return false;
    bool implicit = s_->as<ast::Member>(result).has_value();
    if (const auto ref = s_->as<ast::DeclRef>(result))
      implicit = s_->world().entities.rec(ref->entity).kind == sema::EntityKind::data_member;
    if (!implicit) return false;
    const std::array self{s_->ins().intern_value(ast::VWrittenThis{})};
    const auto object = s_->ins().intern_value(ast::VWrittenOperator{u8(Tk::star), s_->ins().intern_seq(std::span<const ConstId>(self))});
    written_operators_.insert_or_assign(result.id, s_->ins().intern_value(ast::VWrittenMember{
        object, name, s_->ins().intern_seq(std::span<const ast::TemplateArg>{}), false, false}));
    return true;
  }
  void record_written_operator(Ex result, Tk token, std::span<const ConstId> operands) {
    if (!result.ok() || std::ranges::contains(operands, ConstId::none)) return;
    written_operators_.insert_or_assign(result.id, s_->ins().intern_value(
        ast::VWrittenOperator{u8(token), s_->ins().intern_seq(operands)}));
  }
  void record_written_operator(Ex result, Tk token, std::initializer_list<ConstId> operands) {
    record_written_operator(result, token, std::span(operands));
  }
  ConstId written_type(QualType type) {
    const auto canonical = s_->types().canonical(type);
    return s_->ins().intern_value(ast::VType{ast::without_cv(canonical), u8(ast::cv_of(canonical))});
  }
  void record_written_callee(Ex result, NameId name, u32 qualifier_end, bool template_id,
                             std::span<const ast::TemplateArg> args = {}, std::optional<QualType> scope = std::nullopt) {
    if (!writing_constraint_atom_ || !result.ok()) return;
    // A function parameter is written as one, `cl fp_ ... E` (Itanium C++ ABI §5.1.6).
    if (const auto local = s_->as<ast::LocalRef>(result);
        local && (written_function_parameters_.contains(local->local) || written_requires_parameters_.contains(local->local)))
      return;
    // An object called (`ranges::begin(r)`, a customization point object) is its variable's
    // external name, `L <encoding> E` (`written_atom`), as Clang and GCC write it (#1269).
    if (const auto object = s_->as<ast::DeclRef>(result);
        object && s_->world().entities.rec(object->entity).kind == sema::EntityKind::variable)
      return;
    EntityId resolved = EntityId::none;
    // A trailing return type's dependent call names its callee as written: overload resolution
    // waits for the specialization (`cl 1h fp_ E`, Itanium C++ ABI §5.1.6; #1884). A name a
    // class qualifies has no argument-dependent lookup ([basic.lookup.argdep]/1): its one
    // function is the callee already (`L_ZN1S1fEiE`, #1115).
    if (!template_id && (!writing_trailing_return_ || scope)) {
      if (const auto direct = s_->as<ast::DeclRef>(result); direct && s_->types().is_function(result.type())) {
        resolved = direct->entity;
      } else if (const auto overload = s_->address_set(result)) {
        if (overload->decls->size() == 1 && !(overload->decls->front().flags & sema::decl_flag::template_))
          resolved = overload->decls->front().entity;
      } else if (!s_->as<ast::DepName>(result)) {  // a name only argument-dependent lookup finds
        return;
      }
    }
    std::vector<NameId> qualifier;
    for (u32 i = result.begin; i < qualifier_end; ++i) {
      const auto& token = r_->tokens[begin_ + i];
      if (token.kind == Tk::identifier) qualifier.push_back(name_of(token));
    }
    const bool global = r_->tokens[begin_ + result.begin].kind == Tk::coloncolon;
    written_operators_.insert_or_assign(result.id, s_->ins().intern_value(ast::VWrittenCallee{
        name, resolved, s_->ins().intern_seq(std::span<const NameId>(qualifier)), s_->ins().intern_seq(args), global,
        template_id, scope ? written_type(*scope) : ConstId::none}));
  }
  // Whether an operand of `&&` or `||` ends here.
  bool operand_ends(bool primaries, u32 ahead = 0) const {
    const Tk token = kind(ahead);
    return primaries || token == Tk::ampamp || token == Tk::pipepipe || token == Tk::r_paren ||
           token == Tk::semi || i_ + ahead >= end_;
  }
  sema::ConstId constraint_operand(bool primaries, sema::ConstId* written, bool lambda_head) {
    u32 back = i_;
    std::size_t n = s_->diag_count();
    // `( constraint-expression )`, when it is the whole operand.
    if (is(Tk::l_paren)) {
      bump();
      int saved = std::exchange(angle_, 0);
      sema::ConstId c = constraint_expression(false, written);
      angle_ = saved;
      if (accept(Tk::r_paren) && operand_ends(primaries)) return c;
      i_ = back;
      s_->truncate_diags(n);
    }
    // A concept-id, when it is the whole operand: its concept's normal form with the arguments
    // substituted ([temp.constr.normal]/1.4).
    if (auto c = concept_id_constraint(written)) {
      if (operand_ends(primaries)) return *c;
      i_ = back;
      s_->truncate_diags(n);
    }
    u32 begin = pos();
    const sema::Sema::ConstraintAtomScope atom{*s_};
    const bool saved = std::exchange(writing_constraint_atom_, written != nullptr);
    const bool saved_folds = std::exchange(normalizing_constraint_atom_, s_->compatibility() != ast::Compatibility::gcc);
    const u32 deferred_arguments = deferred_atom_arguments_;
    Ex e = primaries ? primary_expression(lambda_head) : binary_expression(3);
    if (written) {
      *written = written_atom(e);
      if (r_->tokens[begin_ + begin].kind == Tk::kw_requires &&
          !s_->ins().values.is<ast::VRequiresExpression>(*written)) *written = sema::ConstId::none;
      if (deferred_arguments != deferred_atom_arguments_) *written = sema::ConstId::none;
    }
    writing_constraint_atom_ = saved;
    normalizing_constraint_atom_ = saved_folds;
    if (auto fold = normalize_fold_constraint(e)) return *fold;
    return constraint_atom(begin, pos());
  }
  // The names in the token range select the atom's parameter mapping.
  ConstId constraint_atom(u32 begin, u32 end) {
    std::vector<NameId> names;
    for (u32 j = begin_ + begin; j < begin_ + end; ++j)
      if (r_->tokens[j].kind == Tk::identifier) names.push_back(name_of(r_->tokens[j]));
    return s_->atom(begin, end, names, fold_element_packs_);
  }
  // `C<args>` or `N::C<args>` naming a concept here: its normal form; none (nothing read) if it
  // is no concept-id.
  std::optional<sema::ConstId> concept_id_constraint(sema::ConstId* written) {
    u32 back = i_;
    std::size_t n = s_->diag_count();
    std::optional<ast::DeclSema> c;
    u32 at = pos();
    const bool qualified = qualified_ahead();
    const bool global = is(Tk::coloncolon);
    if (!qualified && is(Tk::identifier) && kind(1) == Tk::less)
      if (const auto* parameter = s_->template_param(name_of(tok())); parameter && parameter->concept_template) {
        const auto head = *parameter;
        bump();
        if (auto args = template_argument_list()) {
          const auto ref = s_->concept_parameter_id(head, *args);
          if (written) *written = ref;
          return s_->templates().substitute_constraint(ref, {}).value_or(ConstId::none);
        }
        i_ = back;
        s_->truncate_diags(n);
        return std::nullopt;
      }
    if (qualified) {
      u32 next = 0;
      auto sc = nested_name(0, next);
      if (!sc || !sc->ns || kind(next) != Tk::identifier || kind(next + 1) != Tk::less) return std::nullopt;
      c = s_->namespace_template(*sc->ns, name_of(tok(next)), ast::DeclKind::concept_);
      if (!c) return std::nullopt;
      for (u32 j = 0; j <= next; ++j) bump();
    } else {
      if (!is(Tk::identifier) || kind(1) != Tk::less) return std::nullopt;
      c = s_->concept_named(name_of(tok()));
      if (!c) return std::nullopt;
      bump();
    }
    std::vector<sema::WrittenTemplateArgument> argument_spans;
    auto args = template_argument_list(nullptr, nullptr, false, nullptr, /*retain_decltype=*/written != nullptr,
                                       &argument_spans);
    if (!args) {  // read again as an expression, which diagnoses it
      i_ = back;
      s_->truncate_diags(n);
      return std::nullopt;
    }
    auto canonical = *args;
    for (auto& argument : canonical)
      if (argument.kind == ast::TemplateArgKind::type) argument.value = ConstId::none;
    auto normal = s_->concept_constraint(*c, canonical, at, pos(), argument_spans);
    if (normal && written) {
      if (s_->compatibility() == ast::Compatibility::gcc)
        if (auto full = s_->template_arguments(*c, canonical, at)) {
          for (std::size_t i = 0; i < std::min(full->size(), args->size()); ++i)
            if ((*full)[i].kind == ast::TemplateArgKind::type && (*args)[i].kind == ast::TemplateArgKind::type)
              (*full)[i].value = (*args)[i].value;
          *args = std::move(*full);
        }
      *written = written_concept(*c, *args, qualified, global);
    }
    return normal.value_or(sema::ConstId::none);
  }

  bool writing_constraint_atom_ = false;
  bool writing_trailing_return_ = false;  // a function template's trailing return type (#1884)
  u32 written_decltype_count_ = 0;
  bool defer_member_constraint_layout = false;
  bool normalizing_constraint_atom_ = false;
  bool writing_pack_index_ = false;
  u32 deferred_atom_arguments_ = 0;  // value-dependent arguments an atom's satisfaction reads again
  std::map<NodeId, ConstId> written_operators_;
  std::map<NodeId, ConstId> dependent_values_;  // `recording_dependent_value`'s forms, by node
  bool templates_structural(QualType t) { return s_->templates().structural_operand(t); }
  std::map<u32, ast::VRequiresParameter> written_requires_parameters_;
  std::map<u32, ast::VDepFnParam> written_function_parameters_;
  std::map<NameId, ast::VDepFnParam> written_function_packs_;
  std::map<u32, ConstId> written_decltypes_;
  u32 written_requires_depth_ = 0;

  struct FoldConstraintPattern {
    u32 begin = 0;
    u32 end = 0;
    std::vector<sema::PackRef> packs;
    std::optional<Ex> initializer;
    bool initializer_first = false;
    bool disjunction = false;
  };
  std::map<NodeId, FoldConstraintPattern> fold_constraints_;
  std::span<const sema::PackRef> fold_element_packs_;

  std::optional<ConstId> normalize_fold_constraint(Ex expression) {
    while (auto paren = s_->as<ast::Paren>(expression)) expression.id = paren->operand.id;
    const auto found = fold_constraints_.find(expression.id);
    if (found == fold_constraints_.end()) return std::nullopt;
    const auto& pattern = found->second;
    std::vector<u32> packs;
    std::size_t concepts = 0;
    for (const auto& pack : pattern.packs) {
      if (pack.fn != NameId{}) return std::nullopt;
      packs.push_back(u32(pack.depth) << 16 | pack.index);
      for (const auto& head : s_->template_scopes)
        if (pack.index < head.size() && head[pack.index].depth == pack.depth && head[pack.index].concept_template)
          ++concepts;
    }
    const bool concept_pack = concepts != 0;
    const bool spec = s_->compatibility() == ast::Compatibility::spec;
    if (spec && concept_pack && concepts != packs.size()) {
      s_->diag(pattern.begin, Diag::mixed_concept_fold_packs);
      return std::nullopt;
    }
    const auto read_constraint = [&](u32 begin, u32 end, bool expansion) {
      const auto before = s_->diag_count();
      Parser operand(*r_, begin_, begin_ + end, *s_);
      operand.set_questions(questions());
      operand.seek(begin_ + begin);
      operand.fold_element_packs_ = expansion ? std::span<const sema::PackRef>(pattern.packs) : fold_element_packs_;
      if (expansion) s_->begin_pattern();
      const auto normal = operand.constraint_expression(false);
      if (expansion) s_->end_pattern(false, begin, end, /*record=*/false);
      if (!operand.at_end() || normal == ConstId::none || s_->diag_count() != before) {
        s_->truncate_diags(before);
        return ConstId::none;
      }
      return normal;
    };
    const auto operand = read_constraint(pattern.begin, pattern.end, true);
    if (operand == ConstId::none) return std::nullopt;
    const auto op = u8(pattern.disjunction);
    const auto fold = s_->ins().intern_value(ast::VFoldConstraint{
        operand, concept_pack ? ConstId::none : constraint_atom(pattern.begin, pattern.end),
        s_->ins().intern_seq(std::span<const u32>(packs)), op,
        s_->ins().intern_seq(std::span<const ast::FoldPackBinding>{}), concept_pack && !spec, concept_pack && spec});
    if (!pattern.initializer) return fold;
    // [temp.constr.normal]: a binary fold is a unary fold joined with its
    // initializer, in source order. Either side may short-circuit the other.
    const auto initial = read_constraint(pattern.initializer->begin, pattern.initializer->end, false);
    if (initial == ConstId::none) return std::nullopt;
    const std::array clauses{pattern.initializer_first ? initial : fold,
                             pattern.initializer_first ? fold : initial};
    return s_->ins().intern_value(ast::VConstraint{op, s_->ins().intern_seq(std::span<const ConstId>(clauses))});
  }

  // `C` or `N::C` naming a concept here, read; none, with nothing read, otherwise.
  std::optional<ast::DeclSema> concept_name() {
    std::optional<ast::DeclSema> c;
    u32 at = 0;
    if (qualified_ahead()) {
      auto sc = nested_name(0, at);
      if (!sc || !sc->ns || kind(at) != Tk::identifier) return std::nullopt;
      c = s_->namespace_template(*sc->ns, name_of(tok(at)), ast::DeclKind::concept_);
    } else if (is(Tk::identifier)) {
      c = s_->concept_named(name_of(tok()));
    }
    if (!c) return std::nullopt;
    for (u32 j = 0; j <= at; ++j) bump();
    return c;
  }

  // A nested-requirement's constraint-expression, checked where it is written, with the
  // requires-expression's parameters in scope ([expr.prim.req.nested]): its `||` and `&&`
  // short-circuit as satisfaction does ([temp.constr.op]), so an operand that is not checked may be
  // invalid. Its normal form is not needed: subsumption does not look into a requires-expression.
  enum class Truth : u8 { no, yes, dependent, invalid };
  struct NestedConstraintSpans {
    u32 begin;
    std::vector<std::pair<u32, u32>> operands;
    bool decomposable = true;

    void finish_operand(u32 end) {
      if (end > begin) operands.emplace_back(begin, end);
      begin = end + 1;
    }
  };

  // The parser still consumes a discarded operand using provisional function types.
  struct DiscardedConstraintOperand {
    bool& discard;
    bool saved;
    explicit DiscardedConstraintOperand(sema::Sema& sema, bool skipped)
        : discard(sema.in_discarded_constraint_operand), saved(std::exchange(discard, discard || skipped)) {}
    ~DiscardedConstraintOperand() { discard = saved; }
  };
  Truth nested_constraint(bool templated, ConstId* written = nullptr) {
    Truth l = nested_conjunction(templated, written);
    while (accept(Tk::pipepipe)) {
      std::size_t n = s_->diag_count();
      const DiscardedConstraintOperand discard(*s_, l == Truth::yes);
      ConstId rhs = ConstId::none;
      Truth r = nested_conjunction(templated, written ? &rhs : nullptr);
      if (written) *written = written_constraint_op(1, *written, rhs);
      if (l == Truth::yes) {
        s_->drop_failures(n);
        continue;
      }
      if (r == Truth::yes) l = r;
      else if (l == Truth::dependent || r == Truth::dependent) l = Truth::dependent;
      else l = Truth::no;
    }
    return l;
  }
  Truth nested_conjunction(bool templated, ConstId* written) {
    Truth l = nested_operand(templated, written);
    while (accept(Tk::ampamp)) {
      std::size_t n = s_->diag_count();
      const DiscardedConstraintOperand discard(*s_, l == Truth::no || l == Truth::invalid);
      ConstId rhs = ConstId::none;
      Truth r = nested_operand(templated, written ? &rhs : nullptr);
      if (written) *written = written_constraint_op(0, *written, rhs);
      if (l == Truth::no || l == Truth::invalid) {
        s_->drop_failures(n);
        continue;
      }
      if (r == Truth::no || r == Truth::invalid) l = r;
      else if (l == Truth::dependent || r == Truth::dependent) l = Truth::dependent;
    }
    return l;
  }
  Truth nested_operand(bool templated, ConstId* written) {
    const u32 begin = index();
    const bool pattern = s_->in_pattern();
    // Use the pattern's grammar-correct boundary before performing any semantic checks.
    // A discarded operand can otherwise start concept satisfaction in a fresh Sema.
    if (!pattern && s_->in_discarded_constraint_operand)
      if (auto end = questions().nested_constraint_operand_end(begin); end && *end < end_) {
        seek(*end);
        return Truth::invalid;
      }
    // The first inner span exists only when the entire written group can be decomposed.
    // A postfix or tighter binary operator after its `)` makes the operand an atom.
    if (!pattern && is(Tk::l_paren))
      if (auto first_end = questions().nested_constraint_operand_end(begin + 1)) {
        const u32 after = past_parentheses(0);
        if (*first_end < begin + after && kind(after - 1) == Tk::r_paren && operand_ends(false, after)) {
          deep_enough();
          bump();
          const int saved = std::exchange(angle_, 0);
          const Truth group = nested_constraint(templated, written);
          angle_ = saved;
          return expect(Tk::r_paren) ? group : Truth::invalid;
        }
      }
    // First reads and operands that did not parse successfully in the pattern have no extent.
    std::size_t n = s_->diag_count();
    u32 at = pos();
    const bool recording = pattern && !s_->instantiating() && !s_->satisfying_atom;
    struct RestoreRecording {
      bool& active;
      bool saved;
      ~RestoreRecording() { active = saved; }
    } restore{record_nested_constraint_groups_,
              std::exchange(record_nested_constraint_groups_, record_nested_constraint_groups_ || recording)};
    Ex e = binary_expression(3);
    const bool failed = s_->has_error_since(n) || !e.ok();
    if (written && !failed) *written = written_atom(e);
    if (recording && !failed && index() > begin && operand_ends(false))
      questions().record_nested_constraint_operand(begin, index());
    if (failed) {
      if (templated) s_->drop_failures(n);
      return Truth::invalid;
    }
    if (s_->dependent(e)) return Truth::dependent;
    Ex v = s_->rvalue(e);
    if (!s_->types().is(sema::Types::unqualified(s_->types().canonical(v.type())), sema::Builtin::bool_)) {
      s_->diag(at, Diag::constraint_not_bool, v.type());
      return Truth::invalid;
    }
    sema::Evaluated r = sema::Evaluator(*s_, questions()).evaluate(v);
    if (r.dependent) return Truth::dependent;
    if (!r.value) {
      if (!r.type_trait_failure) s_->diag(at, Diag::constraint_not_constant, r.reason);
      return Truth::invalid;
    }
    return s_->world().values.as_signed(*r.value) != 0 ? Truth::yes : Truth::no;
  }

  // A requires-expression ([expr.prim.req]): a `bool` prvalue, true when every requirement is
  // satisfied, value-dependent while one depends on a template parameter. In a templated entity
  // an invalid requirement makes it false; elsewhere it is ill-formed (/5).
  Ex requires_expression() {
    DisableDependentDecayCopy disable{dependent_decay_copy_body};
    const DisableAliasConstraints disable_aliases{alias_constraints_enabled_};
    const TemplateIdLookahead lookahead{*this, true};
    u32 begin = pos();
    bump();
    const bool writing = writing_constraint_atom_;
    const bool parameter_list = is(Tk::l_paren);
    const u32 outer_depth = written_requires_depth_;
    std::vector<QualType> written_parameters;
    std::vector<ast::WrittenRequirement> written_requirements;
    s_->push_scope();
    const bool templated = s_->templated();
    const bool substituting = s_->instantiating();
    const std::size_t param_diags = s_->diag_count();
    const std::size_t first_local = s_->locals().size();
    const std::size_t first_pack = s_->param_pack_count();
    auto close_requires_scope = [&] {
      s_->pop_scope();
      s_->discard_local_declarations(first_local);
      s_->discard_param_packs(first_pack);
      if (writing) {
        written_requires_parameters_.erase(written_requires_parameters_.lower_bound(first_local),
                                          written_requires_parameters_.end());
        written_requires_depth_ = outer_depth;
      }
    };
    bool ok = true;
    if (accept(Tk::l_paren)) {
      Suffix params = parameters(ok);
      if (params.explicit_object_at) {  // [expr.prim.req.general]: a parameter-declaration-clause of no function
        s_->diag(*params.explicit_object_at, Diag::explicit_object_position);
        ok = false;
      }
      ok = ok && s_->diag_count() == param_diags;
      if (writing && (!params.params.empty() || s_->compatibility() != ast::Compatibility::gcc))
        ++written_requires_depth_;
      // A function parameter pack instantiated with its elements: its name stands for them in
      // the requirements' expansions ([temp.variadic]/8), as a function's does.
      for (NameId pack : params.empty_packs) s_->declare_param_pack(pack);
      for (std::size_t i = 0; i < params.params.size(); ++i) {
        const Param& p = params.params[i];
        const u32 index = static_cast<u32>(written_parameters.size());
        if (writing) written_parameters.push_back(ast::without_cv(s_->types().canonical(p.type)));
        if (p.name == s_->no_name()) continue;
        const u16 flags = sema::local_flag::parameter | ast::local_flag::requires_parameter;
        if (p.element && (i == 0 || !params.params[i - 1].element || params.params[i - 1].name != p.name))
          s_->declare_param_pack(p.name);  // its first element
        const u32 local = p.element ? s_->declare_pack_element(p.name, p.type, flags)
                                    : s_->declare_local(p.name, p.type, flags, p.at, false);
        if (writing) written_requires_parameters_.emplace(local, ast::VRequiresParameter{outer_depth, index,
                                                                      ast::cv_of(s_->types().canonical(p.type))});
      }
    }
    if (!expect(Tk::l_brace)) {
      close_requires_scope();
      return {NodeId::none, begin, pos()};
    }
    auto skip_requirements = [&](u32 from) {
      i_ = from;
      half_ = false;
      u32 depth = 0;
      while (!at_end()) {
        if (is(Tk::l_brace)) ++depth;
        else if (is(Tk::r_brace)) {
          if (depth == 0) break;
          --depth;
        }
        bump();
      }
    };
    // [expr.prim.req.general]: substitution into the local parameter declarations can fail
    // before a requirement is checked. Consume the body without analysing it in that case.
    if (!ok) {
      skip_requirements(i_);
      accept(Tk::r_brace);
      close_requires_scope();
      if (!templated) return {NodeId::none, begin, pos()};
      s_->drop_failures(param_diags);
      return s_->bool_literal(false, begin, pos());
    }
    const sema::Sema::RequiresBodyScope requirements{*s_};
    bool satisfied = true;
    bool dependent = false;
    bool captured = writing;
    while (!is(Tk::r_brace) && !at_end()) {
      std::size_t n = s_->diag_count();
      u32 before = i_;
      bool failed = false;
      auto substitution_failed = [&] { return substituting && (failed || s_->has_error_since(n)); };
      ast::WrittenRequirement written{ast::RequirementKind::expression, ConstId::none};
      if (is(Tk::kw_typename)) {  // a type-requirement
        const TypeRequirementScope requirement{*this};
        // A type-requirement also accepts an unqualified type-name ([expr.prim.req.type]).
        if (kind(1) == Tk::identifier && !qualified_ahead(1)) {
          const u32 end = kind(2) == Tk::less ? past_template_args(2) : 2;
          if (kind(end) == Tk::semi) bump();
        }
        auto t = type_id();
        failed = !t;
        if (captured && t) {
          const auto canonical = s_->types().canonical(*t);
          written = {ast::RequirementKind::type, s_->ins().intern_value(
              ast::VType{ast::without_cv(canonical), u8(ast::cv_of(canonical))})};
        }
        if (t && s_->types().is_dependent(*t)) dependent = true;
      } else if (accept(Tk::l_brace)) {  // a compound-requirement
        ++s_->unevaluated;
        Ex e = expression();
        if (e.ok() && !s_->dependent(e)) e = s_->resolve_decltype_operand(e, e.begin);
        --s_->unevaluated;
        expect(Tk::r_brace);
        bool dep = s_->dependent(e);
        failed = !e.ok();
        if (captured) written.operand = written_atom(e);
        // `{ e } noexcept`: e is not potentially-throwing ([expr.prim.req.compound]/2), as the
        // operator `noexcept(e)` answers.
        written.noexcept_ = accept(Tk::kw_noexcept);
        if (written.noexcept_ && !dep && !failed && !substitution_failed()) {
          ++s_->unevaluated;
          Ex answer = s_->unary_noexcept(e, e.begin, e.end);
          --s_->unevaluated;
          auto value = s_->as<ast::Literal>(answer);
          if (!value || !s_->ins().values.is<ast::VInt>(value->value)) failed = true;
          else if (s_->ins().values.get<ast::VInt>(value->value).bits.lo == 0) failed = true;
        }
        if (accept(Tk::arrow) && !substitution_failed()) {  // `-> C<args>`: C<decltype((e)), args…> ([expr.prim.req.compound])
          u32 at = pos();
          if (std::optional<ast::DeclSema> c = concept_name()) {
            std::vector<ast::TemplateArg> args;
            if (is(Tk::less)) args = template_argument_list().value_or(std::vector<ast::TemplateArg>{});
            if (captured && e.ok()) {
              auto result_args = args;
              if (s_->compatibility() == ast::Compatibility::gcc) {
                const auto diagnostics = s_->diag_count();
                result_args.insert(result_args.begin(), s_->templates().type_arg(s_->decltype_of(e, true)));
                if (auto full = s_->template_arguments(*c, result_args, at); full && !full->empty())
                  result_args.assign(full->begin() + 1, full->end());
                else captured = false;
                s_->truncate_diags(diagnostics);
              }
              if (captured) written.result_constraint = written_concept(*c, result_args);
            }
            if (!dep && e.ok()) {
              args.insert(args.begin(), s_->templates().type_arg(s_->decltype_of(e, true)));
              auto nf = s_->concept_constraint(*c, args, at);
              auto sat = nf ? s_->questions().satisfied(*nf) : std::optional<bool>(false);
              if (!sat) dependent = true;
              else if (!*sat) failed = true;
            }
          } else {
            s_->diag(at, Diag::not_a_concept, is(Tk::identifier) ? name_of(tok()) : s_->no_name());
            failed = true;
            skip_to_semi();
          }
        }
        if (dep) dependent = true;
      } else if (accept(Tk::kw_requires)) {  // a nested-requirement ([expr.prim.req.nested])
        written.kind = ast::RequirementKind::nested;
        Truth t = nested_constraint(templated, captured ? &written.operand : nullptr);
        if (t == Truth::dependent) dependent = true;
        else if (t != Truth::yes) failed = true;
      } else {  // a simple-requirement
        ++s_->unevaluated;
        Ex e = expression();
        if (e.ok() && !s_->dependent(e)) e = s_->resolve_decltype_operand(e, e.begin);
        --s_->unevaluated;
        failed = !e.ok();
        if (captured) written.operand = written_atom(e);
        if (s_->dependent(e)) dependent = true;
      }
      captured = captured && written.operand != ConstId::none;
      if (captured) written_requirements.push_back(written);
      if (!substitution_failed()) {
        if (!expect(Tk::semi)) skip_to_semi();
        if (i_ == before) bump();  // no progress: drop the token
      }
      if (s_->diag_count() > n || failed) {
        const bool stop = substitution_failed();
        if (stop && s_->satisfying_atom && !failed_requirement) {
          const u32 count = i_ - before;
          const auto at = s_->diagnostic_location(before - begin_);
          failed_requirement = engine::DiagnosticNote{engine::DiagnosticRange{at, std::max(1u, count)},
                                                       sema::diag_id(Diag::requirement_failed), {}};
          const auto diagnoses = std::span(s_->diagnostics()).subspan(n);
          const auto cause = std::ranges::find_if(diagnoses, [](const engine::Diagnostic& d) {
            const auto id = sema::sema_diag_of(d.id);
            return id && sema::message_of(*id).severity == lex::Severity::error;
          });
          if (cause != diagnoses.end()) {
            failed_requirement->id = cause->id;
            failed_requirement->args = cause->args;
            if (cause->id == sema::diag_id(Diag::invalid_operands) && cause->at.item == at.item &&
                cause->at.offset >= at.offset && cause->at.offset - at.offset < count) {
              failed_requirement->id = sema::diag_id(Diag::requirement_operator);
              failed_requirement->args.insert(failed_requirement->args.begin(),
                                             s_->arg(r_->tokens[before + cause->at.offset - at.offset].kind));
            }
          }
        }
        satisfied = false;
        if (templated) s_->drop_failures(n);
        // The template definition parses every requirement. On replay, a failed requirement
        // determines the result before the remaining requirements can instantiate anything.
        // Count braces from its start in case substitution failed inside a braced expression.
        if (stop) {
          skip_requirements(before);
          break;
        }
      }
    }
    expect(Tk::r_brace);
    close_requires_scope();
    if (satisfied && captured && !written_requirements.empty()) {
      auto parameters = s_->ins().intern_seq(std::span<const QualType>(written_parameters));
      auto requirements = s_->ins().intern_seq(std::span<const ast::WrittenRequirement>(written_requirements));
      auto value = s_->ins().intern_value(ast::VRequiresExpression{parameters, requirements, parameter_list});
      return s_->literal(s_->builtin(Builtin::bool_), value, ast::ValueCategory::prvalue, begin, pos());
    }
    if (satisfied && dependent) return s_->dependent_node({}, begin, pos(), s_->builtin(Builtin::bool_));
    return s_->bool_literal(satisfied, begin, pos());
  }

  // ------------------------------------------------------------ fold expressions ([expr.prim.fold])

  static bool fold_operator(Tk k) {
    switch (k) {
    case Tk::plus: case Tk::minus: case Tk::star: case Tk::slash: case Tk::percent: case Tk::caret: case Tk::amp:
    case Tk::pipe: case Tk::lessless: case Tk::greatergreater: case Tk::plusequal: case Tk::minusequal:
    case Tk::starequal: case Tk::slashequal: case Tk::percentequal: case Tk::caretequal: case Tk::ampequal:
    case Tk::pipeequal: case Tk::lesslessequal: case Tk::greatergreaterequal: case Tk::equal: case Tk::equalequal:
    case Tk::exclaimequal: case Tk::less: case Tk::greater: case Tk::lessequal: case Tk::greaterequal:
    case Tk::ampamp: case Tk::pipepipe: case Tk::comma: case Tk::periodstar: case Tk::arrowstar: return true;
    default: return false;
    }
  }
  // Whether the parenthesis here begins a fold-expression: `( ... op`, or at its top level
  // `op ...` followed by `)` or the same operator. Another `...` there (`sizeof...`, an expansion
  // in a template argument list) is not a fold's.
  bool fold_ahead() {
    if (kind(1) == Tk::ellipsis) return fold_operator(kind(2));
    int depth = 0;
    for (u32 j = 1; i_ + j < end_; ++j) {
      Tk k = kind(j);
      if (k == Tk::l_paren || k == Tk::l_square || k == Tk::l_brace) ++depth;
      else if (k == Tk::r_paren || k == Tk::r_square || k == Tk::r_brace) {
        if (depth == 0) return false;
        --depth;
      } else if (k == Tk::ellipsis && depth == 0 && kind(j - 1) != Tk::kw_sizeof && fold_operator(kind(j - 1)) &&
                 (kind(j + 1) == Tk::r_paren || kind(j + 1) == kind(j - 1))) {
        return true;
      }
    }
    return false;
  }
  // Whether the template argument here is a pack expansion: `...` ends it before its `,` or `>`.
  bool argument_expands() {
    int depth = 0;
    for (u32 j = 0; i_ + j < end_; ++j) {
      Tk k = kind(j);
      if (k == Tk::l_paren || k == Tk::l_square || k == Tk::l_brace || k == Tk::less) ++depth;
      else if (k == Tk::r_paren || k == Tk::r_square || k == Tk::r_brace || k == Tk::greater || k == Tk::greatergreater) {
        if (depth == 0) return j > 0 && kind(j - 1) == Tk::ellipsis;
        depth -= k == Tk::greatergreater ? 2 : 1;
        if (depth < 0) return j > 0 && kind(j - 1) == Tk::ellipsis;
      } else if (k == Tk::comma && depth == 0) {
        return j > 0 && kind(j - 1) == Tk::ellipsis;
      }
    }
    return false;
  }
  bool replayed_expression_fold = false;

  Ex constraint_fold_satisfaction(bool disjunction) {
    const u32 begin = pos();
    ConstId written = ConstId::none;
    FoldConstraintPattern normalized;
    const auto elements = fold_pattern(written, normalized, disjunction);
    if (!elements) return {NodeId::none, begin, pos()};
    if (elements->empty()) return s_->bool_literal(!disjunction, begin, pos());
    return elements->back();
  }

  // A fold-expression ([expr.prim.fold]): in a definition one dependent operand; in an
  // instantiation the elements of its pattern nested as [temp.variadic]/11 says, an empty one as
  // /12 says.
  Ex fold_expression(u32 begin) {
    bump();
    int saved = std::exchange(angle_, 0);
    struct Restore {
      int& a;
      int s;
      ~Restore() { a = s; }
    } restore{angle_, saved};
    bool left = false;
    Tk op{};
    std::optional<Ex> init;
    std::optional<std::vector<Ex>> elems;
    ConstId pattern = ConstId::none;
    FoldConstraintPattern normalized;
    if (is(Tk::ellipsis)) {  // ( ... op pattern ), a unary left fold
      bump();
      op = kind();
      bump();
      left = true;
      elems = fold_pattern(pattern, normalized);
    } else {
      // ( pattern op ... ), ( pattern op ... op init ), or ( init op ... op pattern ).
      // Which operand is the pattern: the one that names a pack, as the definition found.
      u32 first = pos();
      bool a_is_pattern = s_->expansion_at(first) != nullptr;
      if (!a_is_pattern && !s_->expansion_at_any()) {
        std::size_t n = s_->diag_count();
        s_->begin_pattern();
        cast_expression();
        // A probe: its packs are neither an expansion nor the enclosing operand's.
        a_is_pattern = !s_->end_pattern(true, first, 0, /*record=*/false).empty();
        s_->truncate_diags(n);
        i_ = begin_ + first;
      }
      if (a_is_pattern) {
        elems = fold_pattern(pattern, normalized);
      } else {
        init = cast_expression();
        left = true;
      }
      op = kind();
      bump();
      if (!expect(Tk::ellipsis)) return {NodeId::none, begin, pos()};
      if (!is(Tk::r_paren)) {
        if (kind() != op) {
          s_->diag(pos(), Diag::unexpected_token, kind());
          return {NodeId::none, begin, pos()};
        }
        bump();
        if (left) elems = fold_pattern(pattern, normalized);
        else init = cast_expression();
      }
    }
    if (!expect(Tk::r_paren)) return {NodeId::none, begin, pos()};
    if (!elems) {
      const Ex result = s_->dependent_node({}, begin, pos());
      const ConstId initial = init ? written_atom(*init) : ConstId::none;
      if (pattern != ConstId::none && (!init || initial != ConstId::none)) {
        const bool initial_first = left && init.has_value();
        written_operators_.insert_or_assign(result.id, s_->ins().intern_value(ast::VWrittenFold{
            u8(op), left, initial_first ? initial : pattern, initial_first ? pattern : initial}));
      }
      if (normalizing_constraint_atom_ && !normalized.packs.empty() && (op == Tk::ampamp || op == Tk::pipepipe)) {
        normalized.initializer = init;
        normalized.initializer_first = left;
        normalized.disjunction = op == Tk::pipepipe;
        fold_constraints_.emplace(result.id, std::move(normalized));
      }
      return result;
    }
    u32 at = begin;
    auto apply = [&](Ex l, Ex r) -> Ex {
      if (op == Tk::comma) return s_->binary(sema::Sema::BinOp::comma, l, r, at);
      if (auto info = binary_operator(op)) return s_->binary(info->op, l, r, at);
      if (auto a = assignment_operator(op)) return s_->assign(*a, l, r, at);
      s_->diag(at, Diag::not_supported, op);
      return {NodeId::none, l.begin, r.end};
    };
    std::vector<Ex>& es = *elems;
    if (es.empty() && !init) {
      if (op == Tk::ampamp) return s_->bool_literal(true, begin, pos());
      if (op == Tk::pipepipe) return s_->bool_literal(false, begin, pos());
      if (op == Tk::comma) return s_->void_prvalue(begin, pos());
      s_->diag(begin, Diag::empty_fold);
      return {NodeId::none, begin, pos()};
    }
    Ex r;
    if (left) {
      std::size_t i = 0;
      r = init ? *init : es[i++];
      for (; i < es.size(); ++i) r = apply(r, es[i]);
    } else {
      std::size_t i = es.size();
      r = init ? *init : es[--i];
      while (i-- > 0) r = apply(es[i], r);
    }
    return {r.id, begin, pos(), r.info};
  }
  // A fold's pattern, a cast-expression: its elements in an instantiation; none in a definition,
  // where the expansion is recorded and the fold is dependent.
  std::optional<std::vector<Ex>> fold_pattern(ConstId& written, FoldConstraintPattern& normalized,
                                              std::optional<bool> constraint = std::nullopt) {
    u32 begin = pos();
    if (const sema::Expansion* x = s_->expansion_at(begin)) {
      sema::Expansion e = *x;
      const std::size_t before = s_->diag_count();
      auto n = s_->expansion_length(e, begin);
      if (!n && !constraint && s_->diag_count() == before) {
        // A pack not bound yet, as a generic lambda's own in its enclosing function's
        // instantiation: the fold stays dependent, and its pattern is read, so that a lambda
        // captures what it names ([expr.prim.lambda.capture]).
        s_->begin_pattern();
        (void)cast_expression();
        s_->end_pattern(true, begin, e.end);
        i_ = begin_ + e.end;
        return std::nullopt;
      }
      std::vector<Ex> out;
      if (!constraint) replayed_expression_fold = true;
      if (n)
        for (std::size_t i = 0; i < *n; ++i) {
          i_ = begin_ + begin;
          s_->begin_pattern();
          s_->push_frame(e.packs, u32(i));
          const Ex element = cast_expression();
          s_->pop_frame();
          s_->end_element(e.packs);
          out.push_back(element);
          if (!constraint) continue;
          if (!element.ok()) break;
          // [temp.constr.fold]: each element is itself a constraint. Its value can
          // keep later elements from being substituted at all.
          const Ex value = s_->rvalue(element);
          const QualType type = ast::without_cv(s_->types().canonical(value.type()));
          if (!s_->types().is(type, Builtin::bool_)) {
            s_->diag(element.begin, Diag::constraint_not_bool, type);
            break;
          }
          const auto evaluated = sema::Evaluator(*s_, questions()).evaluate(value);
          if (!evaluated.value) break;
          const bool satisfied = s_->world().values.as_signed(*evaluated.value) != 0;
          out.back() = s_->bool_literal(satisfied, element.begin, element.end);
          if (satisfied == *constraint) break;
        }
      i_ = begin_ + e.end;
      if (!n) return std::nullopt;
      return out;
    }
    s_->begin_pattern();
    const Ex pattern = cast_expression();
    auto packs = s_->end_pattern(true, begin, pos());
    if (packs.empty()) s_->diag(begin, Diag::expansion_without_pack);
    if (normalizing_constraint_atom_) {
      normalized.begin = begin;
      normalized.end = pos();
      normalized.packs = std::move(packs);
    }
    if (writing_constraint_atom_ || writing_pack_index_) written = written_atom(pattern);
    return std::nullopt;
  }

  // ------------------------------------------------------------ [expr]

  Ex expression(NestedConstraintSpans* spans = nullptr) {
    Ex e = assignment_expression(spans);
    while (is(Tk::comma)) {
      if (spans) spans->decomposable = false;
      u32 at = pos();
      bump();
      Ex r = assignment_expression();
      Ex result = s_->binary(sema::Sema::BinOp::comma, e, r, at);
      if (writing_constraint_atom_) record_written_operator(result, Tk::comma, {written_atom(e), written_atom(r)});
      record_dependent_operator(result, ast::DepOp::op_comma, {e, r},
                                recorded_dependent_value(e).has_value() || recorded_dependent_value(r).has_value());
      e = result;
    }
    return e;
  }

  Ex constant_expression() { return conditional_expression(); }

  static std::optional<sema::Sema::AsgOp> assignment_operator(Tk k) {
    using A = sema::Sema::AsgOp;
    switch (k) {
    case Tk::equal: return A::assign;
    case Tk::starequal: return A::mul;
    case Tk::slashequal: return A::div;
    case Tk::percentequal: return A::rem;
    case Tk::plusequal: return A::add;
    case Tk::minusequal: return A::sub;
    case Tk::lesslessequal: return A::shl;
    case Tk::greatergreaterequal: return A::shr;
    case Tk::ampequal: return A::bit_and;
    case Tk::caretequal: return A::bit_xor;
    case Tk::pipeequal: return A::bit_or;
    default: return std::nullopt;
    }
  }

  // assignment-expression ([expr.assign]): right-associative; its left operand is a
  // logical-or-expression.
  Ex assignment_expression(NestedConstraintSpans* spans = nullptr) {
    if (is(Tk::kw_throw)) {
      if (spans) spans->decomposable = false;
      return throw_expression();
    }
    if (is(Tk::kw_co_yield)) {  // [expr.yield]: co_yield assignment-expression or braced-init-list
      if (spans) spans->decomposable = false;
      const u32 begin = pos();
      bump();
      Ex operand = is(Tk::l_brace) ? s_->braced_argument(braced_init_list()) : assignment_expression();
      return s_->co_yield_expr(operand, begin, pos());
    }
    Ex l = binary_expression(1, spans);
    if (is(Tk::question)) {
      if (spans) spans->decomposable = false;
      return conditional_rest(l);
    }
    if (auto op = assignment_operator(kind())) {
      if (spans) spans->decomposable = false;
      const Tk token = kind();
      u32 at = pos();
      bump();
      if (is(Tk::l_brace)) {
        // [expr.assign]/9: `x = {…}`.
        if (*op != sema::Sema::AsgOp::assign) {
          s_->diag(pos(), Diag::not_supported, Tk::l_brace);
          return {NodeId::none, l.begin, pos()};
        }
        auto b = braced_init_list();
        return s_->assign_list(l, *b, at);
      }
      Ex r = assignment_expression();
      Ex result = s_->assign(*op, l, r, at);
      if (writing_constraint_atom_) record_written_operator(result, token, {written_atom(l), written_atom(r)});
      record_dependent_operator(result, dependent_operator(*op), {l, r});
      return result;
    }
    return l;
  }

  // [expr.throw]: the optional operand is itself an assignment-expression.
  Ex throw_expression() {
    u32 begin = pos();
    bump();
    std::optional<Ex> operand;
    if (!at_end() && !is(Tk::semi) && !is(Tk::comma) && !is(Tk::colon) &&
        !is(Tk::r_paren) && !is(Tk::r_square) && !is(Tk::r_brace) &&
        !(angle_ && (is(Tk::greater) || is(Tk::greatergreater)))) {
      operand = assignment_expression();
    }
    Ex result = s_->throw_expression(operand, begin, pos());
    if (writing_constraint_atom_) {
      if (operand) record_written_operator(result, Tk::kw_throw, {written_atom(*operand)});
      else record_written_operator(result, Tk::kw_throw, {});
    }
    return result;
  }

  Ex conditional_expression() {
    Ex l = binary_expression(1);
    if (is(Tk::question)) return conditional_rest(l);
    return l;
  }

  // A concept-id read as an evaluated template argument keeps a `VDepConcept` value while its
  // arguments are dependent ([temp.arg.nontype], [temp.dep.constexpr]/2).
  bool preserve_concept_value() const { return in_template_value_argument_ && !s_->unevaluated; }
  // A class template member's declaration, read again for each specialization, where nothing else
  // gives the argument a value: a concept-id over a `decltype` type keeps its value (#2653).
  bool non_structural_concept_value() const {
    return preserve_concept_value() && !body && !s_->template_scopes.empty() &&
           s_->current_class != EntityId::none && !class_template_base &&
           !in_type_requirement_ && !namespace_alias_type && !replayed_member_alias_type &&
           !replayed_member_array_bound_ && !replayed_initializer_ && !s_->in_constraint_atom();
  }

  // A conditional in a non-type template parameter's default whose condition is value-dependent
  // keeps a `VDepConditional` value, chosen when the default is used ([temp.param]/16, [expr.cond]).
  bool dependent_default_conditional() const { return !body && in_value_template_default_ && !s_->unevaluated; }

  bool structural_member_argument() const {
    return member_alias_type && in_template_value_argument_ && !s_->unevaluated;
  }

  // A declaration's conditional whose condition is a recorded operator form (`!C<T>`, `N > 2`)
  // and whose alternatives have one integral or enumeration type, or integral types: a
  // `VDepConditional` (#1779). An alternative is a constant, a named variable or a recorded
  // dependent form (`sizeof(T) * E` in `<span>`'s `as_bytes`, #209).
  void record_dependent_conditional(Ex result, Ex cond, Ex t, Ex f) {
    if (!recording_dependent_value() || !result.ok() || !s_->dependent(result) || !s_->dependent(cond)) return;
    // A nested recorded conditional has its own type, though its node's type is dependent
    // while its condition's is.
    for (Ex* e : {&t, &f})
      if (auto formed = recorded_dependent_value(*e); formed && s_->ins().values.is<ast::VDepConditional>(formed->value))
        e->info.type = s_->ins().values.get<ast::VDepConditional>(formed->value).type;
    if (s_->types().is_dependent(t.type()) || s_->types().is_dependent(f.type())) return;
    // The alternatives' type, or their common integral type ([expr.cond]/7).
    const QualType a = s_->types().canonical(sema::Types::unqualified(t.type()));
    const QualType b = s_->types().canonical(sema::Types::unqualified(f.type()));
    QualType type = a;
    if (a != b) {
      if (!s_->types().is_integral(a) || !s_->types().is_integral(b)) return;
      type = s_->types().canonical(s_->integral_common_type(t, f));
    }
    if (!s_->types().is_integral(type) && !s_->types().is_enum(type)) return;
    auto c = dependent_operand(cond);  // a recorded form, or a template parameter (`E ? E : 1`)
    if (!c) return;
    auto x = dependent_operand(t), y = dependent_operand(f);
    const auto alternative = [&](Ex e, const std::optional<ast::TemplateArg>& operand) {
      if (!operand) return false;
      if (s_->dependent(e)) return true;  // its recorded form
      return s_->ins().values.is<ast::VInt>(operand->value) || s_->ins().values.is<ast::VEntity>(operand->value);
    };
    if (!alternative(t, x) || !alternative(f, y)) return;
    const std::array operands{*c, *x, *y};
    dependent_values_.insert_or_assign(
        result.id, s_->ins().intern_value(ast::VDepConditional{type, s_->ins().intern_seq(std::span<const ast::TemplateArg>(operands))}));
  }

  // [expr.cond]: `logical-or-expression ? expression : assignment-expression`.
  Ex conditional_rest(Ex cond) {
    u32 at = pos();
    bump();
    Ex t = expression();
    expect(Tk::colon);
    Ex f = assignment_expression();
    // In a default, and in a declaration's template argument (a deduction guide's result, #1781).
    const bool retain = dependent_default_conditional() || recording_dependent_value();
    Ex result = s_->conditional(cond, t, f, at, structural_member_argument(), retain);
    if (retain) record_dependent_conditional(result, cond, t, f);
    if (writing_constraint_atom_) record_written_operator(result, Tk::question, {written_atom(cond), written_atom(t), written_atom(f)});
    return result;
  }

  // The binary operators from `||` (precedence 1) to pointer-to-member access (12).
  struct BinInfo {
    int prec;
    sema::Sema::BinOp op;
  };
  static std::optional<BinInfo> binary_operator(Tk k) {
    using B = sema::Sema::BinOp;
    switch (k) {
    case Tk::pipepipe: return BinInfo{1, B::logical_or};
    case Tk::ampamp: return BinInfo{2, B::logical_and};
    case Tk::pipe: return BinInfo{3, B::bit_or};
    case Tk::caret: return BinInfo{4, B::bit_xor};
    case Tk::amp: return BinInfo{5, B::bit_and};
    case Tk::equalequal: return BinInfo{6, B::eq};
    case Tk::exclaimequal: return BinInfo{6, B::ne};
    case Tk::less: return BinInfo{7, B::lt};
    case Tk::greater: return BinInfo{7, B::gt};
    case Tk::lessequal: return BinInfo{7, B::le};
    case Tk::greaterequal: return BinInfo{7, B::ge};
    case Tk::spaceship: return BinInfo{8, B::spaceship};
    case Tk::lessless: return BinInfo{9, B::shl};
    case Tk::greatergreater: return BinInfo{9, B::shr};
    case Tk::plus: return BinInfo{10, B::add};
    case Tk::minus: return BinInfo{10, B::sub};
    case Tk::star: return BinInfo{11, B::mul};
    case Tk::slash: return BinInfo{11, B::div};
    case Tk::percent: return BinInfo{11, B::rem};
    case Tk::periodstar: return BinInfo{12, B::dot_star};
    case Tk::arrowstar: return BinInfo{12, B::arrow_star};
    default: return std::nullopt;
    }
  }

  // logical-or-expression down to pm-expression ([expr.mptr.oper]–[expr.log.or]), all
  // left-associative, by precedence climbing.
  Ex binary_expression(int min_prec, NestedConstraintSpans* spans = nullptr) {
    Ex l = cast_expression();
    for (;;) {
      const Tk token = kind();
      auto info = binary_operator(token);
      if (!info || info->prec < min_prec) return l;
      // [temp.names]/4: in a template argument list the first `>` outside parentheses ends it.
      if (angle_ > 0 && (is(Tk::greater) || is(Tk::greatergreater))) return l;
      u32 at = pos();
      auto* logical_spans = info->prec < 3 ? spans : nullptr;
      if (logical_spans) logical_spans->finish_operand(index());
      bump();
      Ex r = binary_expression(info->prec + 1, logical_spans);
      if (!body && in_template_value_argument_ && info->op == sema::Sema::BinOp::logical_and &&
          (s_->dependent(l) || s_->dependent(r))) {
        const auto left = conjunction_operand(l);
        const auto right = conjunction_operand(r);
        if (left && right) {
          if (const auto value = s_->templates().conjunction_value(*left, *right)) {
            l = s_->literal(s_->builtin(Builtin::bool_), *value, ast::ValueCategory::prvalue, l.begin, r.end);
            continue;
          }
        }
      }
      Ex result = s_->binary(info->op, l, r, at);
      if (writing_constraint_atom_ || writing_pack_index_)
        record_written_operator(result, token, {written_atom(l), written_atom(r)});
      if (const auto op = dependent_operator(info->op)) record_dependent_operator(result, *op, {l, r});
      l = result;
    }
  }

  // Diagnoses and abandons the item when the nesting is too deep for the stack (#187).
  void deep_enough() {
    if (!stack::deep()) return;
    s_->diag(pos(), Diag::nested_too_deeply);
    throw TooDeep{};
  }

  Ex spell_discarded_cast(Ex value, u32 begin) {
    auto conversion = s_->as<ast::ImplicitConversion>(value);
    if (!conversion || conversion->conversion != ast::ConversionKind::to_void || value.begin <= begin) return value;
    // The discarded conversion was built at the operand. The written cast starts before it.
    conversion->operand.at += value.begin - begin;
    return s_->node(*conversion, begin, pos(), value.info);
  }

  Ex cast_expression() {
    deep_enough();  // parentheses and casts nest through here
    if (is(Tk::l_paren)) {
      // `(T)e` ([expr.cast]) or a parenthesized expression.
      u32 back = i_, begin = pos();
      bump();
      if (starts_type_id()) {
        // Tentatively: `(T(1)).m` begins with a type too.
        std::size_t n = s_->diag_count();
        auto t = type_id();
        if (t && accept(Tk::r_paren) && !is(Tk::l_brace) && !is(Tk::period) && !is(Tk::arrow)) {
          Ex e = cast_expression();
          Ex r = spell_discarded_cast(s_->c_style_cast_to(e, *t, begin), begin);
          if (writing_constraint_atom_) record_written_operator(r, Tk::l_paren, {written_type(*t), written_atom(e)});
          // `(T)e` is `T(e)` ([expr.type.conv]/2), and the ABI spells both `cv` (§5.1.6).
          record_dependent_construction(r, *t, std::span(&e, 1), ast::DepOp::op_construct, s_->types().is_void(*t));
          return {r.id, begin, pos(), r.info};
        }
        s_->truncate_diags(n);
      }
      i_ = back;
    }
    return unary_expression();
  }

  // Keep the written provenance even when semantic analysis has folded an expression.
  bool literal_arithmetic_tokens(u32 first, u32 last) const {
    const bool clang = s_->compatibility() == ast::Compatibility::clang;
    return std::ranges::all_of(std::span(r_->tokens).subspan(first, last - first), [&](Tok token) {
      switch (token.kind) {
      case Tk::int_lit: {
        const auto& written = r_->literal(token);
        return !written.bad && !written.overflow && written.ud_suffix == lex::no_name;
      }
      case Tk::l_paren: case Tk::r_paren: case Tk::plus: case Tk::minus: case Tk::star:
        return true;
      case Tk::kw___int128: case Tk::kw_signed: case Tk::kw_unsigned:
      case Tk::lessless: case Tk::greatergreater:
        return clang;
      default:
        return false;
      }
    });
  }

  // New-expressions ([expr.new]). A parenthesized type-id uses the abstract declarator;
  // a bare new-type-id greedily takes ptr-operators and cannot have function suffixes.
  Ex new_expression(u32 begin) {
    bump();  // new, after an optional ::
    std::optional<QualType> type;
    std::optional<Ex> bound;
    bool literal_arithmetic_bound = false;
    // new-placement ([expr.new]/1): `( expression-list )`, the allocation function's arguments after
    // the size.
    std::vector<Ex> placement;
    bool excluded = false;
    if (is(Tk::l_paren)) {
      u32 past = i_ + past_parentheses(0);
      bump();
      if (starts_type_id()) {
        // A functional conversion in a placement argument can also start with a type name.
        u32 back = i_;
        int saved = angle_;
        std::size_t diags = s_->diag_count();
        auto parenthesized = type_id(/*placeholder_ok=*/true);
        if (parenthesized && accept(Tk::r_paren) && !starts_type_id()) {
          type = parenthesized;
        } else {
          s_->truncate_diags(diags);
          i_ = back;
          half_ = false;
          angle_ = saved;
        }
      }
      if (!type) {
        if (is(Tk::r_paren)) {
          excluded = true;  // an empty expression-list
          i_ = past;
        } else {
          int saved = std::exchange(angle_, 0);
          do {
            // [temp.variadic]/5: an initializer-clause can be the pattern of a pack expansion.
            auto part = expandable([&] {
              return is(Tk::l_brace) ? s_->braced_argument(braced_init_list()) : assignment_expression();
            });
            placement.insert(placement.end(), part.begin(), part.end());
          } while (accept(Tk::comma));
          angle_ = saved;
          if (!expect(Tk::r_paren) || std::ranges::any_of(placement, [](const Ex& e) { return !e.ok(); }))
            return {NodeId::none, begin, pos()};
        }
        if (accept(Tk::l_paren)) {
          type = type_id(/*placeholder_ok=*/true);
          if (!expect(Tk::r_paren) || !type) return {NodeId::none, begin, pos()};
        }
      }
    }
    if (!type) {
      deduced_class_ok = true;  // [expr.new]/2
      DeclSpec spec = decl_specifiers(/*in_type_id=*/true);
      if (!spec.ok) return {NodeId::none, begin, pos()};
      if (spec.is_static || spec.is_extern || spec.is_constexpr || spec.is_consteval || spec.is_constinit ||
          spec.is_inline || spec.is_typedef) {
        s_->diag(spec.begin, Diag::expected_type_specifier);
        return {NodeId::none, begin, pos()};
      }
      Level l;
      Declarator d;
      d.begin = pos();
      pointer_operators(l, d.ok);
      const Suffix* fn = nullptr;
      type = build(l, spec.type, fn, d, true);
      if (!d.ok) return {NodeId::none, begin, pos()};
      while (is(Tk::l_square) && kind(1) != Tk::l_square) {
        bump();
        int saved = std::exchange(angle_, 0);
        if (is(Tk::r_square)) {
          excluded = true;  // omitted bound
        } else if (bound) {
          excluded = true;  // multiple dimensions
          constant_expression();
        } else {
          const u32 first = i_;
          bound = expression();
          literal_arithmetic_bound = literal_arithmetic_tokens(first, i_);
        }
        angle_ = saved;
        if (!expect(Tk::r_square)) return {NodeId::none, begin, pos()};
        skip_attributes();
      }
    }

    const u32 initializer_at = pos();
    std::unique_ptr<sema::Braced> braces;
    std::optional<std::vector<Ex>> args;
    if (is(Tk::l_brace)) {
      braces = braced_init_list();
    } else if (accept(Tk::l_paren)) {
      args.emplace();
      int saved = std::exchange(angle_, 0);
      if (!is(Tk::r_paren))
        do {
          // [temp.variadic]/5: an initializer-clause can be the pattern of a pack expansion.
          auto part = expandable([&] {
            return is(Tk::l_brace) ? s_->braced_argument(braced_init_list()) : assignment_expression();
          });
          args->insert(args->end(), part.begin(), part.end());
        } while (accept(Tk::comma));
      angle_ = saved;
      if (!expect(Tk::r_paren)) return {NodeId::none, begin, pos()};
    }
    if (excluded) {
      s_->diag(begin, Diag::not_supported, Tk::kw_new);
      return {NodeId::none, begin, pos()};
    }
    // [expr.new]/2: a placeholder for a deduced class type is the new-type-id's whole type, deduced
    // from the new-initializer ([over.match.class.deduct]).
    if (const EntityId templ = s_->types().deduced_class_in(*type); templ != EntityId::none) {
      if (bound || s_->types().kind(*type) != sema::TypeKind::placeholder) {
        s_->diag(begin, Diag::class_deduction_context, s_->world().entities.rec(templ).name);
        return {NodeId::none, begin, pos()};
      }
      std::vector<Ex> given = args ? *args : std::vector<Ex>{};
      const auto form = braces ? sema::Construction::direct_list : sema::Construction::direct;
      const u32 initializer = braces ? braces->begin : args ? initializer_at : begin;
      auto t = s_->deduce_class_type(templ, std::move(given), braces.get(), form, initializer, pos());
      if (!t) return {NodeId::none, begin, pos()};
      type = s_->types().add_cv(*t, sema::Types::cv(*type));
    }
    Ex result = bound ? s_->new_array(*type, *bound, literal_arithmetic_bound, args, braces.get(), begin, pos(), placement)
                      : s_->new_object(*type, args, braces.get(), begin, pos(), placement,
                                       r_->tokens[begin_ + begin].kind == Tk::coloncolon);
    if (writing_constraint_atom_ && result.ok()) record_written_new(result, *type, bound, placement, args, braces.get());
    return result;
  }

  void record_written_new(Ex result, QualType type, const std::optional<Ex>& bound,
                          std::span<const Ex> placement, const std::optional<std::vector<Ex>>& args,
                          const sema::Braced* braces) {
    const auto count = bound ? written_atom(*bound) : ConstId::none;
    std::vector<ConstId> places;
    for (const Ex& argument : placement) places.push_back(written_atom(argument));
    if ((bound && count == ConstId::none) || std::ranges::contains(places, ConstId::none)) return;
    std::vector<ConstId> initializers;
    if (args)
      for (const auto& argument : *args) initializers.push_back(written_atom(argument));
    if (braces)
      for (const auto& argument : braces->clauses)
        initializers.push_back(argument.list || argument.designated ? ConstId::none : written_atom(argument.expr));
    if (std::ranges::contains(initializers, ConstId::none)) return;
    const bool global = r_->tokens[begin_ + result.begin].kind == Tk::coloncolon;
    written_operators_.insert_or_assign(result.id, s_->ins().intern_value(ast::VWrittenNew{
        type, count, s_->ins().intern_seq(std::span<const ConstId>(places)),
        s_->ins().intern_seq(std::span<const ConstId>(initializers)),
        u8(braces ? 2 : args ? 1 : 0), global}));
  }

  Ex delete_expression(u32 begin) {
    bump();  // delete, after an optional ::
    bool array = is(Tk::l_square) && kind(1) == Tk::r_square;
    if (array) {
      bump();
      bump();
    }
    Ex operand = cast_expression();
    Ex result = array ? s_->delete_array(operand, begin, pos())
                      : s_->delete_object(operand, begin, pos(), r_->tokens[begin_ + begin].kind == Tk::coloncolon);
    if (writing_constraint_atom_ && result.ok()) {
      const auto written = written_atom(operand);
      if (written != ConstId::none) {
        const bool global = r_->tokens[begin_ + begin].kind == Tk::coloncolon;
        written_operators_.insert_or_assign(result.id, s_->ins().intern_value(ast::VWrittenDelete{written, array, global}));
      }
    }
    return result;
  }

  bool fold_written_layout(Ex result, bool align) {
    if (!align && s_->compatibility() == ast::Compatibility::gcc) return false;
    const auto literal = s_->as<ast::Literal>(result);
    return literal && s_->ins().values.is<ast::VInt>(literal->value);
  }

  // unary-expression ([expr.unary]).
  Ex unary_expression() {
    deep_enough();  // `++`, `--` and `sizeof` take their operands through here
    u32 begin = pos();
    if (is(Tk::identifier) && (r_->name(tok()) == "__real__" || r_->name(tok()) == "__imag__")) {
      const bool imag = r_->name(tok()) == "__imag__";
      bump();
      return s_->unary(imag ? ast::UnaryOp::imag_part : ast::UnaryOp::real_part, cast_expression(), begin, pos(), begin);
    }
    std::optional<ast::UnaryOp> op;
    switch (kind()) {
    case Tk::kw___extension__: {
      bump();
      const Ex operand = cast_expression();
      return s_->paren(operand, begin, operand.end);
    }
    case Tk::plusplus: op = ast::UnaryOp::pre_inc; break;
    case Tk::minusminus: op = ast::UnaryOp::pre_dec; break;
    case Tk::star: op = ast::UnaryOp::deref; break;
    case Tk::amp: op = ast::UnaryOp::address_of; break;
    case Tk::plus: op = ast::UnaryOp::plus; break;
    case Tk::minus: op = ast::UnaryOp::minus; break;
    case Tk::exclaim: op = ast::UnaryOp::not_; break;
    case Tk::tilde: op = ast::UnaryOp::compl_; break;
    case Tk::kw_sizeof:
      // `sizeof...(P)` ([expr.sizeof]/5).
      if (kind(1) == Tk::ellipsis && kind(2) == Tk::l_paren && kind(3) == Tk::identifier && kind(4) == Tk::r_paren) {
        NameId n = name_of(tok(3));
        for (int i = 0; i < 5; ++i) bump();
        const Ex result = s_->sizeof_pack(n, begin, pos());
        if (writing_constraint_atom_)
          if (auto pack = written_function_packs_.find(n); pack != written_function_packs_.end())
            record_written_operator(result, Tk::ellipsis, {s_->ins().intern_value(pack->second)});
        return result;
      }
      [[fallthrough]];
    case Tk::kw_alignof: {
      // `sizeof(T)`, `sizeof e`, `alignof(T)` ([expr.sizeof], [expr.alignof]); the expression is
      // an unevaluated operand; `sizeof...` is above, and another use of `...` here is not supported.
      bool align = is(Tk::kw_alignof);
      bump();
      if (is(Tk::ellipsis)) {
        s_->diag(pos(), Diag::not_supported, Tk::ellipsis);
        return {NodeId::none, begin, pos()};
      }
      if (is(Tk::l_paren)) {
        // Tentatively a type-id: `sizeof(int(1))` and `sizeof(T{})` are expressions.
        u32 back = i_;
        bump();
        const u32 type_at = pos();
        if (starts_type_id()) {
          std::size_t n = s_->diag_count();
          auto t = type_id();
          if (t && accept(Tk::r_paren)) {
            if (s_->types().is_dependent(*t)) {
              if (align && class_template_base && in_template_value_argument_) {
                ++deferred_argument_checks_;
                return s_->dependent_layout_query(*t, true, begin, pos());
              }
              if (layout_argument_at_ == begin) return s_->dependent_layout_query(*t, align, begin, pos());
            }
            Ex r = s_->size_of(*t, align, begin, pos());
            // A declaration's template argument keeps a value-dependent layout query as its
            // `VDepOp` ([temp.dep.constexpr]/3, #2156).
            if (r.ok() && s_->types().is_dependent(*t) && recording_dependent_value())
              dependent_values_.insert_or_assign(r.id, s_->layout_query_value(*t, align));
            if ((writing_constraint_atom_ || writing_pack_index_) && r.ok() &&
                (!writing_constraint_atom_ || !fold_written_layout(r, align))) {
              if (const auto spelling = written_decltypes_.find(type_at); spelling != written_decltypes_.end())
                record_written_operator(r, align ? Tk::kw_alignof : Tk::kw_sizeof, {spelling->second});
              else written_operators_.insert_or_assign(r.id, s_->layout_query_value(*t, align));
            }
            return {r.id, begin, pos(), r.info};
          }
          if (!t && s_->has_error_since(n)) {
            if (accept(Tk::r_paren)) return {NodeId::none, begin, pos()};
            if (is(Tk::identifier) && kind(1) == Tk::r_paren) {
              bump();
              bump();
              return {NodeId::none, begin, pos()};
            }
          }
          s_->truncate_diags(n);
        }
        i_ = back;
      }
      if (align) {  // [expr.alignof]/1: a type-id only
        s_->diag(pos(), Diag::expected_type_specifier);
        return {NodeId::none, begin, pos()};
      }
      ++s_->unevaluated;
      Ex e = unary_expression();
      --s_->unevaluated;
      if (!e.ok()) return {NodeId::none, begin, pos()};
      if (e.glvalue() && e.info.bit_width) {
        s_->diag(begin, Diag::bit_field_size);
        return {NodeId::none, begin, pos()};
      }
      // [expr.sizeof]: a prvalue operand is materialized even though it is unevaluated.
      if (!e.glvalue() && !s_->require_concrete_call_result(e.type(), e.begin)) return {NodeId::none, begin, pos()};
      const auto operand = writing_constraint_atom_ ? written_atom(e) : ConstId::none;
      bool defer = false;
      if (defer_member_constraint_layout && s_->ins().values.is<ast::VWrittenOperator>(operand)) {
        const auto op = s_->ins().values.get<ast::VWrittenOperator>(operand);
        defer = Tk(op.token) == Tk::star && s_->ins().seqs.size(op.operands) == 1 &&
                s_->ins().values.is<ast::VWrittenThis>(s_->ins().seqs.at(op.operands, 0));
      }
      Ex r = defer ? s_->dependent_layout_query(e.type(), false, begin, pos()) : s_->size_of(e.type(), false, begin, pos());
      if (writing_constraint_atom_ && (s_->dependent(e) || !fold_written_layout(r, false)))
        record_written_operator(r, Tk::kw_sizeof, {operand});
      return {r.id, begin, pos(), r.info};
    }
    case Tk::coloncolon:
      if (kind(1) != Tk::kw_new && kind(1) != Tk::kw_delete) return postfix_expression();
      bump();
      return is(Tk::kw_new) ? new_expression(begin) : delete_expression(begin);
    case Tk::kw_new: return new_expression(begin);
    case Tk::kw_delete: return delete_expression(begin);
    case Tk::kw_noexcept: {
      bump();
      if (!expect(Tk::l_paren)) return {NodeId::none, begin, pos()};
      const int saved = std::exchange(angle_, 0);
      ++s_->unevaluated;
      Ex operand = expression();
      --s_->unevaluated;
      angle_ = saved;
      if (!expect(Tk::r_paren)) return {NodeId::none, begin, pos()};
      Ex result = s_->unary_noexcept(operand, begin, pos());
      if (writing_constraint_atom_) record_written_operator(result, Tk::kw_noexcept, {written_atom(operand)});
      return result;
    }
    case Tk::kw_co_await: {  // [expr.await]: co_await cast-expression
      bump();
      Ex operand = cast_expression();
      return s_->co_await_expr(operand, begin, pos());
    }
    case Tk::caretcaret: {
      unsupported(begin);
      bump();
      cast_expression();
      return {NodeId::none, begin, pos()};
    }
    default: return postfix_expression();
    }
    const Tk token = kind();
    bump();
    bool is_incdec = *op == ast::UnaryOp::pre_inc || *op == ast::UnaryOp::pre_dec;
    auto saved_address = address_op_;
    if (*op == ast::UnaryOp::address_of) address_op_ = begin;
    Ex e = is_incdec ? unary_expression() : cast_expression();
    address_op_ = saved_address;
    if (*op == ast::UnaryOp::address_of && e.begin == begin) return e;  // qualified member address
    Ex result = s_->unary(*op, e, begin, e.end > begin ? e.end : pos(), begin);
    // `&Q::name` already has its `&` from the qualified-id.
    if (const auto formed = dependent_values_.find(e.id); *op == ast::UnaryOp::address_of &&
        formed != dependent_values_.end() && s_->ins().values.is<ast::VDepOp>(formed->second) &&
        s_->ins().values.get<ast::VDepOp>(formed->second).op == ast::DepOp::op_address) {
      if (result.ok() && recording_dependent_value()) dependent_values_.insert_or_assign(result.id, formed->second);
    } else {
      record_dependent_operator(result, dependent_operator(*op), {e});
    }
    if (writing_constraint_atom_ ||
        (writing_pack_index_ && (token == Tk::plus || token == Tk::minus || token == Tk::exclaim || token == Tk::tilde)))
      record_written_operator(result, token, {written_atom(e)});
    return result;
  }

  // This builtin takes a type-id and one assignment-expression (docs/EXTENSIONS.md).
  Ex bit_cast_expression(u32 begin) {
    const NameId name = name_of(tok());
    bump();  // builtin name
    bump();  // '('
    Unangle unangle{angle_};
    const u32 type_at = pos();
    const auto destination = type_id();
    if (!destination || !expect(Tk::comma)) return {NodeId::none, begin, pos()};
    Ex source = assignment_expression();
    if (!expect(Tk::r_paren)) return {NodeId::none, begin, pos()};
    Ex result = s_->bit_cast(*destination, source, begin, pos(), type_at);
    if (writing_constraint_atom_ && result.ok())
      written_operators_.insert_or_assign(result.id, s_->ins().intern_value(ast::VWrittenBuiltin{name}));
    return result;
  }

  // `__builtin_convertvector(assignment-expression, type-id)` (docs/EXTENSIONS.md).
  Ex convertvector_expression(u32 begin) {
    bump();  // builtin name
    bump();  // '('
    Unangle unangle{angle_};
    Ex source = assignment_expression();
    if (!expect(Tk::comma)) return {NodeId::none, begin, pos()};
    const u32 type_at = pos();
    const auto destination = type_id();
    if (!destination || !expect(Tk::r_paren)) return {NodeId::none, begin, pos()};
    return s_->convert_vector(source, *destination, begin, pos(), type_at);
  }

  // [support.types.layout]: a type-id and a direct non-static data member.
  Ex offsetof_expression(u32 begin) {
    const NameId name = name_of(tok());
    bump();  // builtin name
    bump();  // '('
    int saved = std::exchange(angle_, 0);
    auto type = type_id();
    angle_ = saved;
    if (!type || !expect(Tk::comma)) return {NodeId::none, begin, pos()};
    if (!is(Tk::identifier)) {
      expect(Tk::identifier);
      return {NodeId::none, begin, pos()};
    }
    u32 member_at = pos();
    NameId member = name_of(tok());
    bump();
    if (!expect(Tk::r_paren)) return {NodeId::none, begin, pos()};
    Ex result = s_->offset_of(*type, member, begin, pos(), member_at);
    if (writing_constraint_atom_ && result.ok())
      written_operators_.insert_or_assign(result.id, s_->ins().intern_value(ast::VWrittenBuiltin{name}));
    return result;
  }

  // postfix-expression ([expr.post]).
  Ex postfix_expression() {
    const auto before_primary = s_->diag_count();
    Ex e = primary_expression();
    const auto after_primary = s_->diag_count();
    const auto primary_end = pos();
    for (;;) {
      u32 at = pos();
      switch (kind()) {
      case Tk::l_paren: {
        bump();
        Unangle u{angle_};
        std::vector<Ex> args;
        if (!is(Tk::r_paren)) {
          do {
            if (is(Tk::l_brace)) {  // copy-list-initializes its parameter ([dcl.init.list]/1)
              args.push_back(s_->braced_argument(braced_init_list()));
              continue;
            }
            for (const Ex& x : expandable([&] { return assignment_expression(); })) args.push_back(x);
          } while (accept(Tk::comma));
        }
        if (!expect(Tk::r_paren)) return {NodeId::none, e.begin, pos()};
        // A qualified static member can fail deduction during name lookup, before its call is
        // parsed. Add the now-known range without changing when lookup or deduction takes place.
        if (e.failed_callee && at == primary_end) {
          const auto name = s_->diagnostic_location(*e.failed_callee);
          const auto start = s_->diagnostic_location(e.begin);
          auto diagnostics = std::span(s_->diagnostics()).subspan(before_primary, after_primary - before_primary);
          for (auto& diagnostic : diagnostics)
            if (diagnostic.id == sema::diag_id(Diag::auto_undeduced_dependency) && diagnostic.at == name && !diagnostic.range)
              diagnostic.range = engine::DiagnosticRange{start, pos() - e.begin};
        }
        if ((in_template_value_argument_ || in_integral_template_default_) && !s_->unevaluated &&
            std::ranges::all_of(args, [&](Ex argument) {
              if (!argument.ok()) return false;
              if (s_->dependent(argument)) return true;
              while (auto paren = s_->as<ast::Paren>(argument)) {
                argument.begin += paren->operand.at;
                --argument.end;
                argument.id = paren->operand.id;
              }
              // Preserve the expression's ABI spelling by accepting only written literals.
              const auto token = r_->tokens[begin_ + argument.begin].kind;
              return argument.width() == 1 &&
                     (token == Tk::int_lit || token == Tk::char_lit || token == Tk::kw_true || token == Tk::kw_false);
            }))
          if (auto call = s_->dependent_immediate_call(e, args, pos(), in_integral_template_default_)) {
            e = *call;
            ++deferred_immediate_calls_;
            break;
          }
        std::vector<ConstId> operands;
        if (writing_constraint_atom_) {
          operands.push_back(written_atom(e));
          for (Ex arg : args) operands.push_back(written_atom(arg));
        }
        const Ex callee = e;
        std::vector<Ex> arguments;
        if (recording_dependent_value()) arguments = args;
        e = immediate(s_->call(e, std::move(args), pos(), at));
        if (writing_constraint_atom_) record_written_operator(e, Tk::l_paren, operands);
        record_dependent_call(e, callee, arguments);
        break;
      }
      case Tk::l_square: {
        // [expr.sub]: `postfix-expression [ expression-list(opt) ]`, whose initializer-clauses
        // may be braced-init-lists and pack expansions.
        // [dcl.attr.grammar] reserves adjacent '[' tokens for attribute-specifiers.
        if (kind(1) == Tk::l_square) s_->diag(at, Diag::attributes_not_allowed);
        bump();
        Unangle u{angle_};
        std::vector<Ex> args;
        if (!is(Tk::r_square)) {
          do {
            if (is(Tk::l_brace)) {
              args.push_back(s_->braced_argument(braced_init_list()));
              continue;
            }
            for (const Ex& x : expandable([&] { return assignment_expression(); })) args.push_back(x);
          } while (accept(Tk::comma));
        }
        if (!expect(Tk::r_square)) return {NodeId::none, e.begin, pos()};
        std::vector<ConstId> operands;
        if (writing_constraint_atom_) {
          operands.push_back(written_atom(e));
          for (Ex arg : args) operands.push_back(written_atom(arg));
        }
        e = s_->subscript(e, std::move(args), pos(), at);
        if (writing_constraint_atom_) record_written_operator(e, Tk::l_square, operands);
        break;
      }
      case Tk::plusplus:
      case Tk::minusminus: {
        const auto token = kind();
        auto op = token == Tk::plusplus ? ast::UnaryOp::post_inc : ast::UnaryOp::post_dec;
        const Ex operand = e;
        bump();
        e = s_->unary(op, e, e.begin, pos(), at);
        record_dependent_operator(e, dependent_operator(op), {operand});
        if (writing_constraint_atom_ && e.ok() && written_atom(operand) != ConstId::none) {
          // A second, empty operand marks postfix rather than prefix in the ABI.
          const std::array operands{written_atom(operand), ConstId::none};
          written_operators_.insert_or_assign(e.id, s_->ins().intern_value(
              ast::VWrittenOperator{u8(token), s_->ins().intern_seq(std::span<const ConstId>(operands))}));
        }
        break;
      }
      case Tk::period:
      case Tk::arrow: {
        // [expr.ref]: `E1.id-expression` and `E1->id-expression`.
        bool arrow = is(Tk::arrow);
        bump();
        // [over.ref]: a class object's `operator->` yields the pointer the access goes through.
        if (arrow) e = s_->arrow_object(e, at);
        // `E.template f<args>`: the name is a member template's ([temp.names]/3).
        bool keyword = accept(Tk::kw_template);
        const bool global = is(Tk::coloncolon);
        u32 qualifier = global ? 1 : 0;
        while (kind(qualifier) == Tk::identifier && kind(qualifier + 1) == Tk::coloncolon) qualifier += 2;
        if (kind(qualifier) == Tk::tilde) {
          if (!keyword) {
            std::vector<sema::Sema::DestructorQualifier> qualifiers;
            if (global) bump();
            while (is(Tk::identifier)) {
              qualifiers.push_back({name_of(tok()), pos()});
              bump();
              bump();  // ::
            }
            bump();
            const u32 name_at = pos();
            if (!is(Tk::identifier)) {
              s_->diag(name_at, Diag::expected_unqualified_id);
              return {NodeId::none, e.begin, pos()};
            }
            const NameId name = name_of(tok());
            std::optional<QualType> computed_type;
            if (kind(1) == Tk::ellipsis && kind(2) == Tk::l_square) {
              computed_type = pack_index_specifier();
              if (!computed_type) return {NodeId::none, e.begin, pos()};
            } else {
              bump();
            }
            if (!expect(Tk::l_paren) || !expect(Tk::r_paren)) return {NodeId::none, e.begin, pos()};
            e = s_->explicit_destroy(e, arrow, name, pos(), at, name_at, global, qualifiers, computed_type);
            break;
          }
          s_->diag(pos() + qualifier, Diag::not_supported, Tk::tilde);
          seek(index() + qualifier + 1);
          if (is(Tk::identifier)) bump();
          if (is(Tk::l_paren) && kind(1) == Tk::r_paren) seek(index() + 2);
          return {NodeId::none, e.begin, pos()};
        }
        std::optional<NameId> member_class;
        // Recognize a direct invocation with one class qualifier ([expr.ref]), of a member
        // named by an identifier or an operator-function-id (`s.S::operator==(t)`).
        if (qualifier == 2 && !keyword &&
            ((kind(2) == Tk::identifier && kind(3) == Tk::l_paren) ||
             (kind(2) == Tk::kw_operator && !operator_id_suffix(3).empty()))) {
          member_class = name_of(tok());
          bump();
          bump();
        }
        // The identifier can also be an operator-function-id such as `operator()`.
        const auto operator_suffix = is(Tk::kw_operator) ? operator_id_suffix(1) : std::string_view{};
        // `E.operator T`: a member named by a conversion-function-id ([class.conv.fct]).
        if (operator_suffix.empty() && conversion_id_ahead() && !keyword && !member_class) {
          const u32 name_at = pos();
          bump();
          const auto target = conversion_type_id();
          if (!target) return {NodeId::none, e.begin, pos()};
          e = s_->conversion_member(e, arrow, *target, pos(), at, name_at);
          break;
        }
        if (operator_suffix.empty() && !is(Tk::identifier)) {
          if (is(Tk::tilde) || is(Tk::coloncolon) || is(Tk::kw_operator))
            unsupported(pos());
          else
            s_->diag(pos(), Diag::expected_unqualified_id);
          if (!at_end()) bump();
          return {NodeId::none, e.begin, pos()};
        }
        const u32 name_at = pos();
        const auto name = expression_id(operator_suffix);
        if (!name) return {NodeId::none, e.begin, pos()};
        const NameId n = *name;
        // A member template's explicit template arguments ([temp.arg.explicit]): after `template`,
        // or where the member found is a template ([temp.names]/3).
        std::optional<std::vector<ast::TemplateArg>> targs;
        if (!member_class && is(Tk::less) && (keyword || s_->names_member_template(e, arrow, n))) {
          // `object.v<args>`: a static data member template's specialization ([expr.ref]).
          if (auto v = s_->object_variable_template(e, arrow, n)) {
            auto args = template_argument_list();
            if (!args) return {NodeId::none, e.begin, pos()};
            e = s_->object_variable_template_id(e, arrow, *v, *args, name_at, pos());
            break;
          }
          targs = template_argument_list();
          if (!targs) return {NodeId::none, e.begin, pos()};
        }
        if (!operator_suffix.empty() && !targs) {
          if (keyword) {
            s_->diag(pos(), Diag::expected_token, Tk::less);
            return {NodeId::none, e.begin, pos()};
          }
          e = s_->member(e, arrow, n, pos(), at, name_at, member_class);
          break;
        }
        const Ex object = e;
        const auto written_object = writing_constraint_atom_ ? written_atom(object) : ConstId::none;
        const bool dependent_this = s_->declaration_part && targs &&
            s_->ins().values.is<ast::VWrittenThis>(written_object) &&
            std::ranges::any_of(*targs, [&](const ast::TemplateArg& arg) { return s_->dependent(arg); });
        // A dependent member call in a trailing clause is checked at substitution.
        // Class completion may still be processing the member's declaration here.
        if (dependent_this) e = s_->dependent_node({object}, object.begin, pos());
        else e = s_->member(e, arrow, n, pos(), at, name_at, member_class,
                            structural_member_argument() && !keyword && !targs);
        if (writing_constraint_atom_ && !member_class && e.ok()) {
          if (written_object != ConstId::none) {
            const auto args = targs ? std::span<const ast::TemplateArg>(*targs) : std::span<const ast::TemplateArg>{};
            written_operators_.insert_or_assign(e.id, s_->ins().intern_value(ast::VWrittenMember{
                written_object, n, s_->ins().intern_seq(args), arrow, targs.has_value()}));
          }
        }
        if (targs) s_->explicit_template_args(e, std::move(*targs));
        break;
      }
      default: return e;
      }
    }
  }

  Ex va_expression(lex::VaBuiltin op, u32 begin) {
    bump();  // builtin name
    bump();  // (
    int saved = std::exchange(angle_, 0);
    Ex cursor = assignment_expression();
    std::optional<Ex> source;
    std::optional<QualType> fetch;
    bool ok = true;
    using enum lex::VaBuiltin;
    if (op == arg || op == copy || op == legacy_start) {
      ok = expect(Tk::comma);
      if (ok && op == arg) {
        fetch = type_id();
        ok = fetch.has_value();
      } else if (ok) {
        Ex second = assignment_expression();
        ok = second.ok();
        if (op == copy) source = second;
      }
    }
    angle_ = saved;
    if (!expect(Tk::r_paren) || !ok) return {NodeId::none, begin, pos()};
    return s_->va_call(op, cursor, source, fetch, begin, pos());
  }

  std::optional<sema::Sema::ConstructibilityOperand> constructibility_operand(NameId name, bool target) {
    const u32 at = pos();
    struct Unframe {
      sema::Sema* s;
      decltype(s->hide_frames()) saved;
      bool on;
      ~Unframe() {
        if (on) s->restore_frames(std::move(saved));
      }
    } unframe{s_, {}, s_->in_expansion() && argument_expands()};
    if (unframe.on) unframe.saved = s_->hide_frames();

    s_->begin_pattern();
    struct EndPattern {
      sema::Sema* s;
      bool ended = false;
      ~EndPattern() {
        if (!ended) s->end_pattern(false, 0, 0, false);
      }
    } guard{s_};
    auto type = type_id();
    const u32 ellipsis = pos();
    const bool expanded = accept(Tk::ellipsis);
    auto packs = s_->end_pattern(expanded, at, ellipsis, false);
    guard.ended = true;
    if (!type) return std::nullopt;
    auto t = s_->templates();
    const auto arg = t.type_arg(*type);
    const bool names_pack = s_->names_pack(arg);
    if (expanded) {
      if (target) s_->diag(ellipsis, Diag::constructibility_target_pack, name);
      else if (names_pack) return sema::Sema::ConstructibilityOperand{t.expansion_of(arg).type, at};
      else if (packs.empty()) s_->diag(ellipsis, Diag::expansion_without_pack);
      else s_->diag(ellipsis, Diag::constructibility_pack, name);
      return std::nullopt;
    }
    if (!packs.empty() && (names_pack || !s_->in_expansion())) {
      s_->diag(at, Diag::unexpanded_pack, s_->pack_name(packs.front()));
      return std::nullopt;
    }
    return sema::Sema::ConstructibilityOperand{*type, at};
  }

  Ex constructibility_expression(lex::TypeTrait trait, NameId name, u32 begin) {
    bump();
    bump();
    struct Restore {
      int& angle;
      int saved_angle;
      bool& packs;
      bool saved_packs;
      ~Restore() {
        angle = saved_angle;
        packs = saved_packs;
      }
    } restore{angle_, std::exchange(angle_, 0), packs_in_declarators_, std::exchange(packs_in_declarators_, false)};
    // The outer ellipsis belongs to the operand. Nested declarators still parse their own packs.
    std::vector<sema::Sema::ConstructibilityOperand> args;
    bool ok = true;
    bool target = true;
    do {
      if (auto operand = constructibility_operand(name, target)) args.push_back(*operand);
      else ok = false;
      target = false;
    } while (accept(Tk::comma));
    if (!expect(Tk::r_paren) || !ok) return {NodeId::none, begin, pos()};
    Ex result = s_->constructibility_expr(trait, name, args, begin, pos());
    if (writing_constraint_atom_) {
      std::vector<QualType> types;
      for (const auto& operand : args) types.push_back(operand.type);
      record_written_trait(result, trait, name, types);
    }
    if (s_->dependent(result)) ++deferred_argument_checks_;  // An alias can discard this argument.
    return result;
  }

  // Check the written argument before semantic conversions can erase its form.
  bool empty_ordinary_string_argument(u32 first, u32 last) const {
    auto tokens = std::span(r_->tokens).subspan(first, last - first);
    while (tokens.size() >= 2 && tokens.front().kind == Tk::l_paren && tokens.back().kind == Tk::r_paren)
      tokens = tokens.subspan(1, tokens.size() - 2);
    if (tokens.empty() || tokens.front().kind != Tk::string_lit) return false;
    const auto& spelling = r_->literal(tokens.front());
    return spelling.encoding == lex::Encoding::ordinary && spelling.units.empty() &&
           std::ranges::all_of(tokens.subspan(1), [](const Tok& token) {
             return token.kind == Tk::string_lit && token.has(lex::tok_flag::continued);
           });
  }

  // primary-expression ([expr.prim]).
  Ex primary_expression(bool before_lambda_front_attributes = false) {
    u32 begin = pos();
    switch (kind()) {
    case Tk::int_lit:
    case Tk::float_lit: {
      const Tk number = kind();
      const lex::Literal& l = literal();
      bump();
      if (l.bad) return {NodeId::none, begin, pos()};
      if (l.ud_suffix != lex::no_name) {
        auto n = s_->ins().names.intern(lex::literal_operator_name(r_->names[l.ud_suffix]));
        return immediate(s_->numeric_user_literal(n, l, number, begin, pos()));
      }
      return number == Tk::int_lit ? s_->integer_literal(l, begin, pos()) : s_->float_literal(l, begin, pos());
    }
    case Tk::char_lit: {
      const lex::Literal& l = literal();
      bump();
      if (l.bad || l.ud_suffix != lex::no_name) {
        if (!l.bad) s_->diag(begin, Diag::not_supported, Tk::char_lit);
        return {NodeId::none, begin, pos()};
      }
      return s_->char_literal(l, begin, pos());
    }
    case Tk::string_lit: {
      const lex::Literal& l = literal();
      bump();
      while (is(Tk::string_lit) && tok().has(lex::tok_flag::continued)) bump();  // phase 5 joined them
      if (l.bad) return {NodeId::none, begin, pos()};
      if (l.ud_suffix != lex::no_name) {
        auto name = s_->ins().names.intern(lex::literal_operator_name(r_->names[l.ud_suffix]));
        return immediate(s_->string_user_literal(name, l, begin, pos()));
      }
      return s_->string_literal(l, begin, pos());
    }
    case Tk::kw_true:
    case Tk::kw_false: {
      bool v = is(Tk::kw_true);
      bump();
      return s_->bool_literal(v, begin, pos());
    }
    case Tk::kw_nullptr: bump(); return s_->nullptr_literal(begin, pos());
    case Tk::kw_typename: {
      bump();
      const auto diags = s_->diag_count();
      const auto alias_failures = alias_constraint_failures_;
      auto type = qualified_type_ahead()
          ? qualified_type(0, /*checked=*/true, /*type_only=*/false, nullptr, nullptr,
                           /*template_argument=*/false, /*conversion=*/true)
          : std::nullopt;
      if (!type) {
        if (!s_->has_error_since(diags) && alias_constraint_failures_ == alias_failures)
          s_->diag(begin, Diag::expected_type_specifier);
        return {NodeId::none, begin, pos()};
      }
      take_qualified(type->second);
      return type_conversion(type->first, begin);
    }
    case Tk::l_paren: {
      if (fold_ahead()) return fold_expression(begin);
      bump();
      int saved = std::exchange(angle_, 0);
      NestedConstraintSpans spans{index(), {}};
      const auto diagnostics = s_->diag_count();
      Ex e = expression(record_nested_constraint_groups_ ? &spans : nullptr);
      const u32 close = index();
      angle_ = saved;
      if (!expect(Tk::r_paren)) return {NodeId::none, begin, pos()};
      if (record_nested_constraint_groups_ && spans.decomposable && e.ok() && !s_->has_error_since(diagnostics)) {
        spans.finish_operand(close);
        for (auto [first, end] : spans.operands) questions().record_nested_constraint_operand(first, end);
      }
      return s_->paren(e, begin, pos());
    }
    case Tk::identifier: {
      NameId n = name_of(tok());
      // A GNU built-in function ycxx does not have yet: its arguments, which may be types, are
      // skipped (docs/EXTENSIONS.md).
      if (kind(1) == Tk::l_paren && s_->unsupported_builtin(n)) {
        s_->diag(begin, Diag::builtin_unsupported, n);
        bump();
        bump();
        do skip_param();
        while (accept(Tk::comma));
        expect(Tk::r_paren);
        return {NodeId::none, begin, pos()};
      }
      if (kind(1) == Tk::l_paren)
        if (auto op = s_->va_builtin(n)) return va_expression(*op, begin);
      // A builtin with ordinary expression arguments (docs/EXTENSIONS.md).
      if (kind(1) == Tk::l_paren)
        if (const lex::BuiltinFunctionInfo* bf = s_->builtin_function(n)) {
          bump();
          const u32 paren_at = pos();
          bump();
          const u32 args_begin = i_;
          std::vector<Ex> args;
          int saved = std::exchange(angle_, 0);
          const bool probe = bf->function == lex::BuiltinFunction::constant_p;
          s_->unevaluated += probe;
          // An argument may be a pack expansion, as a call's are ([expr.call], [temp.variadic]/5).
          const bool gcc_addressof = bf->function == lex::BuiltinFunction::addressof &&
                                     s_->compatibility() == ast::Compatibility::gcc;
          bool written_expansion = false;
          bool unexpanded = false;
          std::size_t written_arguments = 0;
          if (!is(Tk::r_paren))
            do {
              ++written_arguments;
              for (const Ex& x : expandable([&] { return assignment_expression(); }, &written_expansion, &unexpanded))
                args.push_back(x);
            } while (accept(Tk::comma));
          s_->unevaluated -= probe;
          angle_ = saved;
          if (!expect(Tk::r_paren)) return {NodeId::none, begin, pos()};
          if (gcc_addressof && !s_->builtin_arity(1, written_arguments, begin))
            return {NodeId::none, begin, pos()};
          if (gcc_addressof && written_expansion && !unexpanded) {
            s_->diag(begin, Diag::builtin_addressof_pack);
            return {NodeId::none, begin, pos()};
          }
          if (bf->function == lex::BuiltinFunction::nansl && (unexpanded || args.size() == 1) &&
              std::ranges::all_of(args, [](const Ex& arg) { return arg.ok(); }) &&
              !empty_ordinary_string_argument(args_begin, i_ - 1)) {
            s_->diag(args_begin - begin_, Diag::builtin_nansl_string);
            return {NodeId::none, begin, pos()};
          }
          // Until the pack is expanded the arity is unknown: the call stays dependent, and the
          // instantiation checks the expanded arguments.
          if (unexpanded) {
            if (std::ranges::any_of(args, [](const Ex& a) { return !a.ok(); })) return {NodeId::none, begin, pos()};
            const Ex result = s_->dependent_node(args, begin, pos());
            // In a trailing return type the call is written for the symbol (#1115).
            if (writing_trailing_return_ && writing_constraint_atom_ && result.ok()) {
              std::vector<ConstId> operands{s_->ins().intern_value(ast::VWrittenCallee{
                  n, EntityId::none, s_->ins().intern_seq(std::span<const NameId>{}),
                  s_->ins().intern_seq(std::span<const ast::TemplateArg>{}), false, false, ConstId::none, true})};
              for (const Ex& arg : args) operands.push_back(written_atom(arg));
              record_written_operator(result, Tk::l_paren, operands);
            }
            return result;
          }
          Ex r = s_->builtin_call(*bf, std::move(args), begin, pos(), paren_at);
          return {r.id, begin, pos(), r.info};
        }
      if (kind(1) == Tk::l_paren && s_->builtin_bit_cast(n)) return bit_cast_expression(begin);
      if (kind(1) == Tk::l_paren && s_->builtin_convertvector(n)) return convertvector_expression(begin);
      if (kind(1) == Tk::l_paren && s_->builtin_offsetof(n)) return offsetof_expression(begin);
      // A type-testing built-in, `__is_same(T, U)` (docs/EXTENSIONS.md).
      if (kind(1) == Tk::l_paren)
        if (const lex::TypeTraitInfo* tr = s_->type_trait(n); tr && !tr->transforms) {
          if (tr->variadic) return constructibility_expression(tr->trait, n, begin);
          bump();
          bump();
          std::vector<QualType> args;
          bool ok = true;
          int saved = std::exchange(angle_, 0);
          for (int i = 0; i < tr->arity; ++i) {
            if (i > 0 && !expect(Tk::comma)) ok = false;
            auto t = ok ? type_id() : std::nullopt;
            if (!t) ok = false;
            else args.push_back(*t);
          }
          angle_ = saved;
          if (!expect(Tk::r_paren) || !ok) return {NodeId::none, begin, pos()};
          Ex result = s_->trait_expr(tr->trait, n, args, begin, pos());
          record_written_trait(result, tr->trait, n, args);
          if (tr->replay_dependent && s_->dependent(result)) {
            ++deferred_argument_checks_;  // Even an alias that erases the argument must replay it.
            if (tr->trait == lex::TypeTrait::array_rank) ++deferred_rank_checks_;
          }
          return result;
        }
      if (qualified_ahead()) return qualified_id(begin, before_lambda_front_attributes);
      // `X<args>(…)` and `X<args>{…}` for a class template X ([expr.type.conv]).
      if (kind(1) == Tk::less && s_->names_type_template(n)) {
        auto t = class_template_type();
        if (!t) return {NodeId::none, begin, pos()};
        return type_conversion(*t, begin);
      }
      // `T...[I](args)` or `T...[I]{…}` ([expr.type.conv]) for a template type parameter pack T.
      if (kind(1) == Tk::ellipsis && kind(2) == Tk::l_square)
        if (const ast::TemplateParamSema* p = s_->template_param(n); p && p->kind == ast::TemplateArgKind::type && p->pack) {
          auto t = pack_index_specifier();
          if (!t) return {NodeId::none, begin, pos()};
          return type_conversion(*t, begin);
        }
      // A pack-index-expression `p...[I]` ([expr.prim.pack.index]) for any other pack.
      if (kind(1) == Tk::ellipsis && kind(2) == Tk::l_square) return pack_index_expression(begin);
      if ((kind(1) == Tk::l_paren || kind(1) == Tk::l_brace))
        if (auto t = s_->class_name(n, false, true, pos())) {
          // `T(args)` or `T{…}` ([expr.type.conv]), T a type name: a class, an enumeration, a
          // typedef-name or a template parameter.
          bump();
          return type_conversion(*t, begin);
        }
      // `C(args)` or `C{…}` for a class template C: a placeholder for a deduced class type
      // ([expr.type.conv]/1, [dcl.type.class.deduct]).
      if ((kind(1) == Tk::l_paren || kind(1) == Tk::l_brace))
        if (EntityId templ = s_->deducible_template(n); templ != EntityId::none || s_->dependent_deducible_param(n)) {
          bump();
          return deduced_type_conversion(templ, begin);
        }
      if (kind(1) == Tk::coloncolon) return qualified_id(begin, before_lambda_front_attributes);
      bump();
      if (is(Tk::less))
        if (const auto* parameter = s_->template_param(n); parameter && parameter->concept_template) {
          const auto head = *parameter;
          const auto args = template_argument_list();
          if (!args) return {NodeId::none, begin, pos()};
          return s_->concept_parameter_expression(head, *args, begin, pos(), writing_constraint_atom_);
        }
      if (writing_constraint_atom_ && is(Tk::less))
        if (auto c = s_->concept_named(n)) {
          std::vector<sema::WrittenTemplateArgument> written;
          auto args = template_argument_list(nullptr, nullptr, /*expand_empty=*/false, nullptr,
                                             /*retain_decltype=*/false, &written);
          if (!args) return {NodeId::none, begin, pos()};
          return written_concept_expression(*c, *args, begin, false, false, written);
        }
      // A name that lookup finds nothing or only functions for is a template-name too: argument-
      // dependent lookup finds the function template of `h<int>(n::S{})` ([temp.names]/3, P0846R0).
      const bool template_name = is(Tk::less) && s_->is_template_name(n);
      const bool adl_only = is(Tk::less) && !template_name && s_->adl_template_name(n);
      if (template_name || adl_only) {
        // A template-id ([temp.names]): `f<args>`.
        VariableArgumentReplay replay{{}, template_argument_replay_ == TemplateArgumentReplay::variable_initializer};
        const bool replay_values = template_argument_replay_ != TemplateArgumentReplay::none && !s_->unevaluated &&
                                   s_->variable_template(n, std::nullopt, /*initializer=*/true);
        std::vector<sema::WrittenTemplateArgument> written;
        auto args = template_argument_list(nullptr, nullptr, /*expand_empty=*/false, replay_values ? &replay : nullptr,
                                           /*retain_decltype=*/false, template_name ? &written : nullptr);
        if (!args) return {NodeId::none, begin, pos()};
        if (!replay.deferred.empty()) {
          auto v = s_->variable_template(n, begin, /*initializer=*/true);
          if (!v) return {NodeId::none, begin, pos()};
          s_->unqualified_variable_template_access(*v, n, begin);
          if (template_argument_replay_ == TemplateArgumentReplay::member_array_bound)
            return s_->dependent_variable_template_id(*v, *args, begin, pos(), false, false, {}, written);
          return s_->replayed_variable_template_id(*v, *args, replay.deferred, begin, pos(), written);
        }
        // [temp.dep.expr]/3: a template-id with a dependent argument is type-dependent.
        if (std::ranges::any_of(*args, [&](const ast::TemplateArg& a) { return s_->dependent(a); })) {
          if (in_template_value_argument_ && !adl_only) {
            const auto diags = s_->diag_count();
            if (auto v = s_->variable_template(n, begin))
              return s_->dependent_variable_template_id(*v, *args, begin, pos(), false, false, {}, written);
            if (s_->has_error_since(diags)) return {NodeId::none, begin, pos()};
            // A value-dependent concept-id ([temp.dep.constexpr]/2) keeps its value as the
            // argument, substituted when the template-id's own arguments are.
            if (auto c = s_->concept_named(n))
              return s_->concept_id_expr(*c, *args, begin, pos(), preserve_concept_value(),
                                         non_structural_concept_value(), written);
            if (is(Tk::l_paren) && kind(1) == Tk::r_paren) {
              Ex callee = s_->name_expr(n, begin, pos(), true);
              if (!callee.ok()) return callee;
              if (auto call = deferred_immediate_template_call(callee, *args)) return *call;
            }
          }
          // A call of it is a dependent call ([temp.dep.candidate]): its instantiation adds
          // argument-dependent lookup.
          if (is(Tk::l_paren)) s_->dependent_calls.push_back(begin);
          s_->capture_this_for_dependent_name(n, begin, pos());
          Ex result = s_->dependent_node({}, begin, pos());
          if (is(Tk::l_paren)) record_written_callee(result, n, begin, /*template_id=*/true, *args);
          return result;
        }
        if (adl_only) {
          // The callee is the functions lookup found, or a `DepName`; the call adds what
          // argument-dependent lookup finds ([basic.lookup.argdep]). Without a call, an
          // undeclared name is reported.
          Ex callee = s_->name_expr(n, begin, pos(), is(Tk::l_paren));
          if (!callee.ok()) return callee;
          if (is(Tk::l_paren)) record_written_callee(callee, n, begin, /*template_id=*/true, *args);
          return s_->adl_template_id(callee, n, std::move(*args));
        }
        if (writing_constraint_atom_ && is(Tk::l_paren)) {
          Ex result = s_->template_id(n, *args, begin, pos(), written);
          record_written_callee(result, n, begin, /*template_id=*/true, *args);
          return result;
        }
        return s_->template_id(n, std::move(*args), begin, pos(), written);
      }
      const bool callee = is(Tk::l_paren);
      const bool immediate_default_call = callee && in_integral_template_default_ && !s_->unevaluated;
      Ex result = s_->name_expr(n, begin, pos(), callee, immediate_default_call);
      if (record_implicit_member(result, n)) return result;
      if (callee) record_written_callee(result, n, begin, /*template_id=*/false);
      if (callee) record_current_instantiation_callee(result, n);
      else record_current_instantiation_member(result, n);
      return result;
    }
    case Tk::coloncolon:
      if (!allocation_operator_ahead(1)) return qualified_id(begin, before_lambda_front_attributes);
      bump();
      return allocation_function_id(begin);
    case Tk::kw_decltype: {
      if (kind(1) == Tk::l_paren) {
        const Tk after = kind(past_parentheses(1));
        if (after == Tk::coloncolon) return qualified_id(begin, before_lambda_front_attributes);
        if (after == Tk::l_paren || after == Tk::l_brace) {
          if (auto type = decltype_expression_type()) return type_conversion(*type, begin);
          return {NodeId::none, begin, pos()};
        }
      }
      s_->diag(begin, Diag::expected_expression);
      return {NodeId::none, begin, begin};
    }
    case Tk::kw_this: bump(); return s_->this_expr(begin, pos());
    case Tk::kw_requires: return requires_expression();
    case Tk::kw_auto:
      if (kind(1) == Tk::l_paren || kind(1) == Tk::l_brace) {
        const Tk open = kind(1);
        bump();
        Ex operand = single_auto_initializer();
        Ex result = s_->decay_copy(operand, begin, pos(), dependent_decay_copy_body && in_params_ == 0);
        // Written as the functional cast to the placeholder it is ([expr.type.conv]/1).
        if (writing_constraint_atom_)
          record_written_operator(result, open, {written_type(s_->types().placeholder(false)), written_atom(operand)});
        return {result.id, begin, pos(), result.info};
      }
      s_->diag(begin, Diag::expected_expression);
      return {NodeId::none, begin, pos()};
    case Tk::kw_dynamic_cast:
    case Tk::kw_static_cast:
    case Tk::kw_const_cast:
    case Tk::kw_reinterpret_cast: {
      const Tk cast = kind();
      bump();
      if (!expect(Tk::less)) return {NodeId::none, begin, pos()};
      auto t = type_id();
      if (!t || !expect(Tk::greater) || !expect(Tk::l_paren)) return {NodeId::none, begin, pos()};
      int saved = std::exchange(angle_, 0);
      Ex e = expression();
      angle_ = saved;
      if (!expect(Tk::r_paren)) return {NodeId::none, begin, pos()};
      Ex r;
      if (cast == Tk::kw_dynamic_cast) r = s_->dynamic_cast_to(e, *t, begin, pos());
      else if (cast == Tk::kw_const_cast) r = s_->const_cast_to(e, *t, begin);
      else if (cast == Tk::kw_reinterpret_cast) r = s_->reinterpret_cast_to(e, *t, begin);
      else r = s_->static_cast_to(e, *t, begin, /*named_static_cast=*/true);
      r = spell_discarded_cast(r, begin);
      if (writing_constraint_atom_ || (writing_pack_index_ && cast == Tk::kw_static_cast))
        record_written_operator(r, cast, {written_type(*t), written_atom(e)});
      if (cast == Tk::kw_static_cast) record_dependent_construction(r, *t, std::span(&e, 1), ast::DepOp::op_static_cast);
      return {r.id, begin, pos(), r.info};
    }
    case Tk::l_square:
      // [dcl.attr.grammar]/7: `[[` begins an attribute-specifier only, never a lambda.
      if (kind(1) == Tk::l_square) {
        s_->diag(begin, Diag::not_supported, Tk::l_square);
        bump();
        return {NodeId::none, begin, pos()};
      }
      return lambda_expression();
    case Tk::kw_operator:
      if (auto suffix = operator_id_suffix(1); !suffix.empty() || literal_operator_ahead()) {
        auto n = expression_id(suffix);
        if (!n) return {NodeId::none, begin, pos()};
        if (is(Tk::less) && s_->is_template_name(*n)) {
          s_->diag(begin, Diag::not_supported, Tk::kw_operator);
          return {NodeId::none, begin, pos()};
        }
        return s_->name_expr(*n, begin, pos(), is(Tk::l_paren));
      }
      if (allocation_operator_ahead()) return allocation_function_id(begin, /*unqualified=*/true);
      [[fallthrough]];
    case Tk::tilde:
      s_->diag(begin, Diag::not_supported, kind());
      bump();
      return {NodeId::none, begin, pos()};
    case Tk::kw_typeid: {
      // `typeid ( type-id )` or `typeid ( expression )` ([expr.typeid]). As for sizeof, the
      // parenthesized operand is a type-id when it can be one.
      bump();
      if (!expect(Tk::l_paren)) return {NodeId::none, begin, pos()};
      if (starts_type_id()) {
        const u32 back = i_;
        const std::size_t n = s_->diag_count();
        const auto t = type_id();
        if (t && accept(Tk::r_paren)) return s_->typeid_of_type(*t, begin, pos());
        s_->truncate_diags(n);
        i_ = back;
      }
      const int saved = std::exchange(angle_, 0);
      const Ex operand = expression();
      angle_ = saved;
      if (!expect(Tk::r_paren)) return {NodeId::none, begin, pos()};
      return s_->typeid_of_expression(operand, begin, pos());
    }
    default:
      if (simple_type_keyword(kind()) && (kind(1) == Tk::l_paren || kind(1) == Tk::l_brace)) {
        // `int(x)`, `unsigned{}` ([expr.type.conv]): one simple-type-specifier keyword.
        QualType t = decl_specifiers().type;
        return type_conversion(t, begin);
      }
      s_->diag(begin, Diag::expected_expression);
      return {NodeId::none, begin, begin};
    }
  }
  // `operator new` and the like after `::` (`unqualified` false), which names the global
  // functions, or alone, which unqualified lookup finds, in a class scope first.
  Ex allocation_function_id(u32 begin, bool unqualified = false) {
    bump();  // operator
    const auto name = allocation_operator_name();
    return s_->allocation_name_expr(name, begin, pos(), unqualified, is(Tk::l_paren));
  }

  static bool simple_type_keyword(Tk k) {
    switch (k) {
    case Tk::kw_void: case Tk::kw_bool: case Tk::kw_char: case Tk::kw_char8_t: case Tk::kw_char16_t:
    case Tk::kw_char32_t: case Tk::kw_wchar_t: case Tk::kw_short: case Tk::kw_int: case Tk::kw_long:
    case Tk::kw_signed: case Tk::kw_unsigned: case Tk::kw_float: case Tk::kw_double: case Tk::kw___int128:
    case Tk::kw__Float32: case Tk::kw__Float64:
      return true;
    default: return false;
    }
  }
  // A pack-index-specifier `T...[I]` ([dcl.type.pack.index]) from `T`, consumed. I is a converted
  // constant expression of type std::size_t: integral or unscoped enumeration, not narrowing
  // ([expr.const]). A non-type template parameter named alone keeps its own type, as symbols
  // write a substituted index; any other index is converted.
  std::optional<QualType> pack_index_specifier() {
    const u32 at = pos();
    const NameId name = name_of(tok());
    bump();
    bump();
    bump();
    const u32 index_at = pos();
    // `I` or `(I)`, a non-type parameter named alone.
    u32 open = 0;
    while (kind(open) == Tk::l_paren) ++open;
    bool alone = kind(open) == Tk::identifier;
    for (u32 k = 1; alone && k <= open; ++k) alone = kind(open + k) == Tk::r_paren;
    alone = alone && kind(2 * open + 1) == Tk::r_square;
    const ast::TemplateParamSema* named = alone ? s_->template_param(name_of(tok(open))) : nullptr;
    // The parameter's own type, before the promotion the expression went through.
    const bool own_type = named && named->kind == ast::TemplateArgKind::value && s_->types().is_integral(named->type);
    const auto mode = s_->compatibility();
    const bool saved = std::exchange(writing_pack_index_, mode != ast::Compatibility::spec && !own_type);
    // A value-dependent index keeps its operators and qualified names as a `VDep*` value, as a
    // template argument does: it is part of the type ([temp.dep.constexpr], [temp.over.link]/5).
    const auto saved_value_argument = std::exchange(in_template_value_argument_, s_->unevaluated);
    Ex written = constant_expression();
    in_template_value_argument_ = saved_value_argument;
    const ConstId captured = writing_pack_index_ ? written_atom(written) : ConstId::none;
    writing_pack_index_ = saved;
    Ex ie = s_->promote(written);
    const QualType it = ie.type();
    if (ie.ok() && !s_->types().is_dependent(it) && !s_->types().is_integral(it) && !s_->is_unscoped_enum(it)) {
      s_->diag(index_at, Diag::pack_index_not_constant);
      ie = Ex{};
    }
    auto index = template_value(ie, own_type ? named->type : s_->types().builtin(Builtin::unsigned_long));
    if (!expect(Tk::r_square) || !index) return std::nullopt;
    ConstId spelling = ConstId::none;
    if (s_->ins().values.is<ast::VEntity>(captured) || s_->ins().values.is<ast::VWrittenOperator>(captured)) {
      spelling = captured;
    } else if (s_->ins().values.is<ast::VInt>(captured)) {
      if (s_->types().is_enum(written.type())) {
        spelling = captured;
      } else if (mode == ast::Compatibility::clang) {
        while (auto paren = s_->as<ast::Paren>(written)) {
          written.begin += paren->operand.at;
          written.id = paren->operand.id;
        }
        const auto kind = r_->tokens[begin_ + written.begin].kind;
        if (kind == Tk::int_lit || kind == Tk::char_lit || kind == Tk::kw_true || kind == Tk::kw_false)
          spelling = captured;
      }
    }
    return s_->pack_index_type(name, at, *index, index_at, spelling);
  }
  // A pack-index-expression `p...[I]` ([expr.prim.pack.index]) from `p`, consumed: `p` names a
  // function parameter pack or a non-type template parameter pack, and I is a converted constant
  // expression of type std::size_t ([dcl.type.pack.index]/1), read as `pack_index_specifier`'s.
  // Packs the index names are the enclosing pattern's (`(f(t...[Is]) + ...)`); `p` is not.
  Ex pack_index_expression(u32 begin) {
    const NameId name = name_of(tok());
    bump();
    bump();
    bump();
    const u32 index_at = pos();
    int saved = std::exchange(angle_, 0);
    Ex ie = s_->promote(constant_expression());
    angle_ = saved;
    const QualType it = ie.type();
    if (ie.ok() && !s_->types().is_dependent(it) && !s_->types().is_integral(it) && !s_->is_unscoped_enum(it)) {
      s_->diag(index_at, Diag::pack_index_not_constant);
      ie = Ex{};
    }
    // A value-dependent index is known when the expression is instantiated. Its `VDep*` form is
    // kept where it has one, for the element's type in a signature (`decltype(t...[I])`).
    std::optional<ConstId> index;
    if (ie.ok() && s_->dependent(ie)) {
      Ex operand = ie;
      while (auto paren = s_->as<ast::Paren>(operand)) operand.id = paren->operand.id;
      if (auto lit = s_->as<ast::Literal>(operand); lit && s_->ins().values.is_dependent(lit->value)) index = lit->value;
      else if (auto formed = recorded_dependent_value(ie)) index = formed->value;
      else index = s_->world().ins.intern_value(ast::VDepParam{sema::dependent_depth, 0});
    } else if (ie.ok()) {
      index = template_value(ie, it);  // in its promoted type, for the sign check
    }
    if (!expect(Tk::r_square) || !index) return {NodeId::none, begin, pos()};
    return s_->pack_index_expr(name, *index, begin, pos(), index_at);
  }
  // `C(args)` or `C{…}` at the `(` or `{`, C a class template: the type class template argument
  // deduction gives it from the initializer, then the conversion ([expr.type.conv]/1). Without
  // `templ`, C is a type template template parameter not bound yet: the type is dependent.
  Ex deduced_type_conversion(EntityId templ, u32 begin) {
    const u32 open = pos();
    std::unique_ptr<sema::Braced> list;
    std::vector<Ex> args;
    sema::Construction form = sema::Construction::direct;
    if (is(Tk::l_brace)) {
      form = sema::Construction::direct_list;
      list = braced_init_list();
    } else {
      bump();
      if (!is(Tk::r_paren))
        do {
          for (const Ex& x : expandable([&] { return assignment_expression(); }))
            args.push_back(x);
        } while (accept(Tk::comma));
      if (!expect(Tk::r_paren)) return {NodeId::none, begin, pos()};
    }
    auto t = templ == EntityId::none ? std::optional(s_->builtin(Builtin::dependent))
                                     : s_->deduce_class_type(templ, args, list.get(), form, open, pos());
    if (!t) return {NodeId::none, begin, pos()};
    if (list) return s_->list_conversion_extent(s_->list_init(*t, *list), begin, pos());
    Ex r = s_->functional_cast(*t, std::move(args), begin, pos());
    return {r.id, begin, pos(), r.info};
  }
  // `T(args)` or `T{…}` at the `(` or `{` ([expr.type.conv]).
  Ex type_conversion(QualType t, u32 begin) {
    if (is(Tk::l_brace)) {
      bool written_expansion = false;
      auto b = braced_init_list(&written_expansion);
      if (!s_->unevaluated && !s_->check_destructor_access(t, begin)) return {NodeId::none, begin, pos()};
      Ex r = s_->list_init(t, *b);
      if (!written_expansion) s_->note_explicit_aggregate_prvalue(t, *b, r, begin);
      r = s_->list_conversion_extent(r, begin, pos());
      if (writing_constraint_atom_ && !written_expansion) {
        std::vector<ConstId> operands{written_type(t)};
        for (const auto& clause : b->clauses)
          operands.push_back(clause.designated || clause.list ? ConstId::none : written_atom(clause.expr));
        record_written_operator(r, Tk::l_brace, operands);
      }
      if (!written_expansion && std::ranges::none_of(b->clauses, [](const auto& c) { return c.designated || c.list; })) {
        std::vector<Ex> args;
        for (const auto& clause : b->clauses) args.push_back(clause.expr);
        record_dependent_construction(r, t, args, ast::DepOp::op_construct_list);
      }
      return r;
    }
    if (!expect(Tk::l_paren)) return {NodeId::none, begin, pos()};
    std::vector<Ex> args;
    // Each argument may be a pack expansion, `T(a...)` ([expr.type.conv], [temp.variadic]/5), as
    // a call's are.
    if (!is(Tk::r_paren))
      do
        for (const Ex& x : expandable([&] { return assignment_expression(); })) args.push_back(x);
      while (accept(Tk::comma));
    if (!expect(Tk::r_paren)) return {NodeId::none, begin, pos()};
    const bool lambda_result = lambda_result_operand_ == begin && is(Tk::semi);
    std::vector<ConstId> operands;
    if (writing_constraint_atom_) {
      operands.push_back(written_type(t));
      for (Ex arg : args) operands.push_back(written_atom(arg));
    }
    const std::vector<Ex> written = recording_dependent_value() ? args : std::vector<Ex>{};
    Ex r = lambda_result ? s_->lambda_result_cast(t, std::move(args), begin, pos())
                        : s_->functional_cast(t, std::move(args), begin, pos());
    if (writing_constraint_atom_) record_written_operator(r, Tk::l_paren, operands);
    record_dependent_construction(r, t, written, ast::DepOp::op_construct);
    return {r.id, begin, pos(), r.info};
  }

  // A namespace named by `N`, `N::M` or `::N` ([namespace.alias], [namespace.udir]), consumed.
  std::optional<ast::EntityId> namespace_spec() {
    u32 at = pos();
    std::optional<sema::Sema::Scope> s;
    std::optional<u32> ambiguous_module_namespace;
    u32 next = 0;
    if (is(Tk::identifier) && kind(1) != Tk::coloncolon) {
      bool ambiguous = false;
      s = s_->scope_named(name_of(tok()), std::nullopt, &ambiguous, /*search_block_import_types=*/false);
      if (s && ambiguous && s_->is_module_namespace_branch(*s)) ambiguous_module_namespace = 0;
      else if (s) {
        bump();
        if (s->ns) return s->ns;
      }
    } else {
      s = nested_name(0, next, /*member_pointer=*/false, /*checked=*/false,
                      QualifierLookup::namespace_specifier, /*check_injected_access=*/false,
                      nullptr, nullptr, nullptr, nullptr, /*committed_type=*/false, &ambiguous_module_namespace);
      if (!ambiguous_module_namespace && s && kind(next) == Tk::identifier) {
        bool ambiguous = false;
        auto m = s_->scope_member(*s, name_of(tok(next)), /*assume_dependent_type=*/false, &ambiguous);
        if (m && ambiguous && s_->is_module_namespace_branch(*m)) ambiguous_module_namespace = next;
        else {
          for (u32 j = 0; j <= next; ++j) bump();
          if (m && m->ns) return m->ns;
        }
      }
    }
    if (ambiguous_module_namespace) {
      const u32 component = *ambiguous_module_namespace;
      s_->diag(at + component, Diag::ambiguous_name, name_of(tok(component)));
      skip_to_semi();
      return std::nullopt;
    }
    s_->diag(at, Diag::not_a_namespace, s_->no_name());
    skip_to_semi();
    return std::nullopt;
  }

  // braced-init-list ([dcl.init.general]): `{ initializer-clause, … }`, or with designators
  // `{ .m = e, .n{…} }` ([dcl.init.aggr]). `*unexpanded` is set when one of its own clauses is a
  // pack expansion that stays one dependent clause, so the number of clauses is not known yet.
  std::unique_ptr<sema::Braced> braced_init_list(bool* written_expansion = nullptr,
                                                 std::size_t* written_clauses = nullptr,
                                                 bool* unexpanded = nullptr) {
    deep_enough();  // nested braced lists
    auto b = std::make_unique<sema::Braced>();
    b->begin = pos();
    expect(Tk::l_brace);
    while (!is(Tk::r_brace) && !at_end()) {
      if (written_clauses) ++*written_clauses;
      sema::Braced::Clause c;
      c.begin = pos();
      if (is(Tk::period) && kind(1) == Tk::identifier) {
        bump();
        c.designated = true;
        c.designator = name_of(tok());
        bump();
        c.direct_list = is(Tk::l_brace);
        if (!c.direct_list && !expect(Tk::equal)) {
          skip_to_brace_end();
          break;
        }
      }
      if (c.designated) {
        if (is(Tk::l_brace)) c.list = braced_init_list();
        else c.expr = assignment_expression();
        b->clauses.push_back(std::move(c));
      } else {
        // An initializer-clause may be a pack expansion ([dcl.init.general]/1).
        const auto elements = expandable([&] {
          return is(Tk::l_brace) ? s_->braced_argument(braced_init_list()) : assignment_expression();
        }, written_expansion, unexpanded);
        for (const Ex& element : elements) {
          sema::Braced::Clause clause;
          clause.begin = c.begin;
          clause.list = s_->take_braced_list(element);
          if (!clause.list) clause.expr = element;
          b->clauses.push_back(std::move(clause));
        }
      }
      if (!accept(Tk::comma)) break;
    }
    if (!expect(Tk::r_brace)) skip_to_brace_end();
    b->end = pos();
    return b;
  }
  // After an error in a braced list: past its closing `}`.
  void skip_to_brace_end() {
    int depth = 0;
    while (!at_end()) {
      Tk k = kind();
      if (k == Tk::semi && depth == 0) return;
      bump();
      if (k == Tk::l_brace || k == Tk::l_paren || k == Tk::l_square) ++depth;
      if (k == Tk::r_brace || k == Tk::r_paren || k == Tk::r_square) {
        if (depth == 0) return;
        --depth;
      }
    }
  }

  // The caller has recognized the empty operand list of a dependent immediate call.
  std::optional<Ex> deferred_immediate_template_call(Ex callee, std::span<const ast::TemplateArg> args,
                                                    bool allow_class_result = false) {
    auto call = s_->dependent_immediate_template_call(callee, args, pos() + 2, allow_class_result);
    if (call) {
      ++deferred_immediate_calls_;
      if (s_->types().is_class(call->type())) ++deferred_class_immediate_calls_;
      bump();
      bump();
    }
    return call;
  }

  // A qualified-id ([expr.prim.id.qual]): `N::x`, `::x`, `C::m`, `E::e`, `N::C::f`.
  Ex qualified_id(u32 begin, bool before_lambda_front_attributes = false) {
    u32 next = 0;
    auto address = address_op_ && *address_op_ + 1 == begin ? address_op_ : std::nullopt;
    std::vector<TypeQualifier> type_qualifiers;
    std::optional<u32> committed_failure;
    std::optional<u32> ambiguous_namespace;
    std::optional<u32> ambiguous_module_namespace;
    const auto diags = s_->diag_count();
    auto s = nested_name(0, next, /*member_pointer=*/false, substituting_partial_arguments || address.has_value(),
                         QualifierLookup::ordinary, /*check_injected_access=*/true, &type_qualifiers,
                         /*failed_qualifier=*/nullptr, &committed_failure, &ambiguous_namespace,
                         /*committed_type=*/false, &ambiguous_module_namespace);
    if (ambiguous_module_namespace) {
      const u32 component = *ambiguous_module_namespace;
      s_->diag(begin + component, Diag::ambiguous_name, name_of(tok(component)));
      for (u32 j = 0; j < std::max(next, component + 1); ++j) bump();
      while (is(Tk::identifier) || is(Tk::coloncolon)) bump();
      return {NodeId::none, begin, pos()};
    }
    if (committed_failure) {
      for (u32 j = 0; j < *committed_failure; ++j) bump();
      while (is(Tk::identifier) || is(Tk::coloncolon)) bump();
      return {NodeId::none, begin, pos()};
    }
    // `S::template f<args>`: f names a template ([temp.names]/3).
    bool keyword = s && kind(next) == Tk::kw_template && kind(next + 1) == Tk::identifier;
    if (keyword) ++next;
    std::string_view suffix;
    if (s && kind(next) == Tk::kw_operator) suffix = operator_id_suffix(next + 1);
    const bool allocation_operator = s && allocation_operator_ahead(next);
    const bool dependent_conversion = before_lambda_front_attributes && s && s->type && !keyword &&
                                      conversion_id_ahead(next) && s_->types().is_dependent(*s->type);
    if (!s || (suffix.empty() && !allocation_operator && !lookup_id_ahead(next) && !dependent_conversion)) {
      if (!decltype_qualifier_ahead()) {
        s_->diag(begin, Diag::not_a_namespace, is(Tk::identifier) ? name_of(tok()) : s_->no_name());
      } else {
        if (!s_->has_error_since(diags)) s_->diag(begin, Diag::not_a_namespace, s_->no_name());
        for (u32 j = past_parentheses(1); j != 0; --j) bump();
      }
      while (is(Tk::identifier) || is(Tk::coloncolon)) bump();
      return {NodeId::none, begin, pos()};
    }
    const NameId ambiguous_name = ambiguous_namespace ? name_of(tok(*ambiguous_namespace)) : s_->no_name();
    for (u32 j = 0; j < next; ++j) bump();
    if (dependent_conversion) {
      // The conversion-function-id is dependent. Constraint satisfaction
      // replays this atom with the template arguments substituted.
      bump();
      if (!conversion_type_id(before_lambda_front_attributes)) return {NodeId::none, begin, pos()};
      return s_->dependent_node({}, begin, pos(), std::nullopt, ast::ValueCategory::lvalue);
    }
    u32 name_at = pos();
    bool operator_name = allocation_operator || !suffix.empty() || literal_operator_ahead();
    auto name = expression_id(suffix);
    if (!name) return {NodeId::none, begin, pos()};
    if (ambiguous_namespace && in_integral_template_default_ && is(Tk::l_paren)) {
      s_->diag(begin + *ambiguous_namespace, Diag::ambiguous_name, ambiguous_name);
      return {NodeId::none, begin, pos()};
    }
    NameId n = *name;
    auto scope_expr = [&](bool immediate_call = false) {
      // [expr.unary.op]: `&C::m` can form a pointer to member. Parentheses or postfix
      // operations make the operand something other than the qualified-id itself.
      bool postfix = is(Tk::l_paren) || is(Tk::l_square) || is(Tk::period) || is(Tk::arrow) ||
                     is(Tk::plusplus) || is(Tk::minusminus);
      if (member_alias_type && in_template_value_argument_ && !s_->unevaluated && next == 2 &&
          !postfix && !address && !keyword && s->type &&
          s_->types().is_dependent(*s->type) &&
          (is(Tk::greater) || is(Tk::greatergreater) || is(Tk::comma) || is(Tk::r_paren))) {
        auto value = s_->ins().intern_value(ast::VDepMember{s_->types().canonical(*s->type), n});
        return s_->literal(s_->builtin(Builtin::dependent), value, ast::ValueCategory::lvalue, begin, pos());
      }
      const bool check_all_bases = in_template_value_argument_ && next == 2 &&
          (member_alias_type || s_->scope_names_static_data_member(*s, n));
      return s_->scope_expr(*s, n, begin, name_at, pos(), postfix ? std::nullopt : address, check_all_bases, immediate_call);
    };
    if (operator_name) {
      if (is(Tk::less) && s_->scope_names_template(*s, n)) {
        s_->diag(name_at, Diag::not_supported, Tk::kw_operator);
        return {NodeId::none, begin, pos()};
      }
      return scope_expr();
    }
    const bool qualified_value_template = s->ns && in_template_value_argument_ && is(Tk::less);
    const bool immediate_template = qualified_value_template && s_->namespace_names_call_template(*s->ns, n);
    if (s->ns && is(Tk::less) && !immediate_template) {
      // [expr.type.conv] permits a namespace-qualified simple-template-id as the
      // target type of a functional conversion.
      const auto diags = s_->diag_count();
      if (auto tmpl = s_->namespace_expression_type_template(*s->ns, n, name_at)) {
        const u32 ranks = deferred_rank_checks_;
        std::vector<sema::WrittenTemplateArgument> written;
        auto args = template_argument_list(nullptr, nullptr, /*expand_empty=*/false, nullptr,
                                           /*retain_decltype=*/false, &written);
        if (!args) return {NodeId::none, begin, pos()};
        auto type = type_template_id(*tmpl, *args, name_at, deferred_rank_checks_ != ranks, false, written);
        if (!type) return {NodeId::none, begin, pos()};
        return type_conversion(*type, begin);
      }
      if (s_->has_error_since(diags)) return {NodeId::none, begin, pos()};
    }
    // `C::M<args>(…)` or `C::M<args>{…}` ([expr.type.conv]): a member alias template's
    // specialization as the target type of a functional conversion ([temp.mem]).
    if (s->type && is(Tk::less)) {
      bool dependent = false;
      if (auto tmpl = s_->member_template_scope(*s, n, keyword, dependent)) {
        s_->member_template_access(*s->type, tmpl->entity, n, name_at);
        const u32 ranks = deferred_rank_checks_;
        std::vector<sema::WrittenTemplateArgument> written;
        auto args = template_argument_list(nullptr, nullptr, /*expand_empty=*/false, nullptr,
                                           /*retain_decltype=*/false, &written);
        if (!args) return {NodeId::none, begin, pos()};
        auto type = type_template_id(*tmpl, *args, name_at, deferred_rank_checks_ != ranks, false, written);
        if (!type) return {NodeId::none, begin, pos()};
        return type_conversion(*type, begin);
      }
    }
    // `N::T(args)` or `N::T{…}` ([expr.type.conv]): a qualified type name, unless a function or
    // variable of the name hides it. Here an unresolved dependent name does not denote a type
    // ([temp.res.general]), so `Q<T>::f(args...)` goes through postfix call parsing.
    // `N::C(args)` or `N::C{…}` for a class template C: a deduced class type ([expr.type.conv]/1).
    if ((is(Tk::l_paren) || is(Tk::l_brace)) && s->ns && !s_->scope_names_object(*s, n))
      if (auto c = s_->namespace_class_template(*s->ns, n)) return deduced_type_conversion(c->entity, begin);
    if ((is(Tk::l_paren) || is(Tk::l_brace)) && !s_->scope_names_object(*s, n)) {
      const std::size_t diags = s_->diag_count();
      if (auto hit = s_->qualified_injected_type(*s, n, name_at, /*type_only=*/false); hit.found) {
        if (!hit.type || s_->has_error_since(diags)) return {NodeId::none, begin, pos()};
        for (const auto& qualifier : type_qualifiers)
          s_->type_member_access(qualifier.scope, qualifier.name, qualifier.at, /*direct_alias_only=*/true);
        return type_conversion(*hit.type, begin);
      }
      if (auto t = s_->scope_type(*s, n, /*assume_dependent_type=*/false)) {
        for (const auto& qualifier : type_qualifiers)
          s_->type_member_access(qualifier.scope, qualifier.name, qualifier.at, /*direct_alias_only=*/true);
        s_->type_member_access(*s, n, name_at, /*direct_alias_only=*/!substituting_partial_arguments);
        return type_conversion(*t, begin);
      }
    }
    if (is(Tk::less)) {
      if (s->ns && !immediate_template) {
        auto diags = s_->diag_count();
        auto c = s_->namespace_concept_for_expression(*s->ns, n, name_at);
        if (c || s_->has_error_since(diags)) {
          if (ambiguous_namespace)
            s_->diag(begin + *ambiguous_namespace, Diag::ambiguous_name,
                     ambiguous_name);
          std::vector<sema::WrittenTemplateArgument> written;
          auto args = template_argument_list(nullptr, nullptr, /*expand_empty=*/true, nullptr,
                                             /*retain_decltype=*/false, &written);
          if (!c || !args || ambiguous_namespace) return {NodeId::none, begin, pos()};
          if (writing_constraint_atom_) {
            const bool global = r_->tokens[begin_ + begin].kind == Tk::coloncolon;
            return written_concept_expression(*c, *args, begin, true, global, written);
          }
          return s_->concept_id_expr(*c, *args, begin, pos(), preserve_concept_value(),
                                     non_structural_concept_value(), written);
        }
      }
      // `N::v<args>`: a variable template of the namespace ([temp.names]/3).
      if (s->ns && !immediate_template)
        if (auto v = s_->namespace_template(*s->ns, n, ast::DeclKind::variable)) {
          VariableArgumentReplay replay{{}, template_argument_replay_ == TemplateArgumentReplay::variable_initializer};
          const bool replay_values = template_argument_replay_ != TemplateArgumentReplay::none && !s_->unevaluated;
          std::vector<sema::WrittenTemplateArgument> written;
          auto args = template_argument_list(nullptr, nullptr, /*expand_empty=*/false, replay_values ? &replay : nullptr,
                                             /*retain_decltype=*/false, &written);
          if (!args) return {NodeId::none, begin, pos()};
          if (!replay.deferred.empty()) {
            if (ambiguous_namespace) {
              s_->diag(begin + *ambiguous_namespace, Diag::ambiguous_name, ambiguous_name);
              return {NodeId::none, begin, pos()};
            }
            auto known = s_->namespace_template(*s->ns, n, ast::DeclKind::variable, name_at);
            if (!known) return {NodeId::none, begin, pos()};
            if (template_argument_replay_ == TemplateArgumentReplay::member_array_bound)
              return s_->dependent_variable_template_id(*known, *args, begin, pos(), false, false, {}, written);
            return s_->replayed_variable_template_id(*known, *args, replay.deferred, begin, pos(), written);
          }
          if (std::ranges::any_of(*args, [&](const ast::TemplateArg& a) { return s_->dependent(a); })) {
            std::vector<NameId> qualifier;
            if (s_->compatibility() != ast::Compatibility::gcc)
              for (u32 i = begin; i < name_at; ++i) {
                const auto& token = r_->tokens[begin_ + i];
                if (token.kind == Tk::identifier) qualifier.push_back(name_of(token));
              }
            return s_->dependent_variable_template_id(*v, *args, begin, pos(), true,
                                                       r_->tokens[begin_ + begin].kind == Tk::coloncolon, qualifier, written);
          }
          return s_->variable_template_id(*v, *args, begin, pos(), written);
        }
      // `C::v<args>`: a static data member template of class C ([temp.mem], [temp.names]/3).
      if (s->type)
        if (auto v = s_->scope_variable_template(*s, n)) {
          s_->member_template_access(*s->type, v->entity, n, name_at);
          VariableArgumentReplay replay{{}, template_argument_replay_ == TemplateArgumentReplay::variable_initializer};
          const bool replay_values = template_argument_replay_ != TemplateArgumentReplay::none && !s_->unevaluated;
          std::vector<sema::WrittenTemplateArgument> written;
          auto args = template_argument_list(nullptr, nullptr, /*expand_empty=*/false, replay_values ? &replay : nullptr,
                                             /*retain_decltype=*/false, &written);
          if (!args) return {NodeId::none, begin, pos()};
          if (!replay.deferred.empty()) {
            if (template_argument_replay_ == TemplateArgumentReplay::member_array_bound)
              return s_->dependent_variable_template_id(*v, *args, begin, pos(), false, false, {}, written);
            return s_->replayed_variable_template_id(*v, *args, replay.deferred, begin, pos(), written);
          }
          if (std::ranges::any_of(*args, [&](const ast::TemplateArg& a) { return s_->dependent(a); }))
            return s_->dependent_variable_template_id(*v, *args, begin, pos(), false, false, {}, written);
          return s_->variable_template_id(*v, *args, begin, pos(), written);
        }
      // `S::f<args>`: a member template of class S or a function template of namespace S, with
      // explicit arguments ([temp.arg.explicit]).
      if (keyword || (qualified_value_template ? immediate_template : s_->scope_names_template(*s, n))) {
        auto args = template_argument_list();
        if (!args) return {NodeId::none, begin, pos()};
        const bool dependent_args = std::ranges::any_of(*args, [&](const ast::TemplateArg& a) { return s_->dependent(a); });
        const bool immediate_call = s->ns && in_template_value_argument_ &&
                                    is(Tk::l_paren) && kind(1) == Tk::r_paren;
        if ((immediate_call || immediate_template) && ambiguous_namespace) {
          s_->diag(begin + *ambiguous_namespace, Diag::ambiguous_name, ambiguous_name);
          return {NodeId::none, begin, pos()};
        }
        Ex r = scope_expr(immediate_call || immediate_template);
        if (r.ok() && !s_->dependent(r) && dependent_args) {
          if (immediate_call) {
            const bool allow_class_result = namespace_alias_type && in_template_value_argument_ == s_->unevaluated;
            if (auto call = deferred_immediate_template_call(r, *args, allow_class_result)) return *call;
          }
          Ex result = s_->dependent_node({}, begin, pos());
          if (s->ns && is(Tk::l_paren)) record_written_callee(result, n, name_at, /*template_id=*/true, *args);
          else if (written_class_callee(*s)) record_written_callee(result, n, name_at, true, *args, s->type);
          return result;
        }
        if (s->ns && is(Tk::l_paren)) record_written_callee(r, n, name_at, /*template_id=*/true, *args);
        else if (written_class_callee(*s)) record_written_callee(r, n, name_at, true, *args, s->type);
        s_->explicit_template_args(r, std::move(*args));
        return r;
      }
    }
    const bool immediate_default_call = s->ns && in_integral_template_default_ && !s_->unevaluated && is(Tk::l_paren);
    const bool postfix_member = is(Tk::l_paren) || is(Tk::l_square) || is(Tk::period) || is(Tk::arrow) ||
                                is(Tk::plusplus) || is(Tk::minusminus);
    Ex result = scope_expr(immediate_default_call);
    if (writing_constraint_atom_ && result.ok() && s->type && s_->types().is_dependent(*s->type))
      written_operators_.insert_or_assign(result.id, s_->ins().intern_value(ast::VDepMember{s_->types().canonical(*s->type), n}));
    if (recording_dependent_value() && result.ok() && s->type && s_->types().is_dependent(*s->type) &&
        templates_structural(*s->type)) {  // before `(`, the callee of a call (#1855)
      // `&Q::name` is formed here with its `&` ([expr.unary.op]/3).
      const auto member = s_->ins().intern_value(ast::VDepMember{s_->types().canonical(*s->type), n});
      if (address && !postfix_member) {
        const std::array operand{ast::TemplateArg{ast::TemplateArgKind::value, s_->builtin(Builtin::dependent), member}};
        dependent_values_.insert_or_assign(result.id, s_->ins().intern_value(ast::VDepOp{
            ast::DepOp::op_address, s_->ins().intern_seq(std::span<const ast::TemplateArg>(operand))}));
      } else {
        dependent_values_.insert_or_assign(result.id, member);
      }
    }
    if (s->ns && is(Tk::l_paren)) record_written_callee(result, n, name_at, /*template_id=*/false);
    else if (written_class_callee(*s)) record_written_callee(result, n, name_at, false, {}, s->type);
    return result;
  }
  // A call's callee `S::f` that a non-dependent class qualifies, in a trailing return type (#1115).
  bool written_class_callee(const sema::Sema::Scope& s) {
    return writing_trailing_return_ && is(Tk::l_paren) && s.type && !s_->types().is_dependent(*s.type) &&
           s_->types().is_class(*s.type);
  }

  // ------------------------------------------------------------ [stmt]

  Ex compound_statement(bool barrier = false) {
    s_->push_scope();
    if (barrier) s_->jump_barrier();
    Ex body = compound_in_scope();
    s_->pop_scope();
    return body;
  }

  Ex compound_in_scope() {
    u32 begin = pos();
    if (!expect(Tk::l_brace)) return {NodeId::none, begin, begin};
    std::vector<Ex> stmts;
    while (!is(Tk::r_brace) && !at_end()) {
      u32 before = i_;
      stmts.push_back(statement());
      if (i_ == before) bump();  // no progress: drop the token
    }
    expect(Tk::r_brace);
    std::vector<ast::Child> cs;
    for (const Ex& st : stmts)
      if (st.ok()) cs.push_back(sema::Sema::at(st, begin));
    return s_->node(ast::Compound{s_->builder().list(cs)}, begin, pos());
  }


  // [except.pre], [except.handle]: each handler declaration shares its compound's scope.
  Ex try_statement() {
    u32 begin = pos();
    if (!s_->check_exception_construct(begin, Tk::kw_try)) {
      skip_substatement();
      return {NodeId::none, begin, pos()};
    }
    bump();
    s_->enter_try_body();
    Ex body = compound_statement(/*barrier=*/true);
    s_->leave_try_body();
    const auto handlers = exception_handlers(begin);
    if (!handlers) return {NodeId::none, begin, pos()};
    return s_->node(ast::TryBlock{sema::Sema::at(body, begin), *handlers}, begin, pos());
  }

  std::optional<ast::ChildList> exception_handlers(u32 begin, bool constructor = false) {
    if (!expect(Tk::kw_catch)) return std::nullopt;
    std::vector<ast::Child> handlers;
    std::optional<u32> catch_all_at;
    do {
      u32 at = pos() - 1;
      if (catch_all_at) {
        s_->diag(*catch_all_at, Diag::catch_all_not_last);
        catch_all_at.reset();
      }
      if (!expect(Tk::l_paren)) break;
      s_->push_scope();
      s_->jump_barrier();
      const QualType placeholder = s_->builtin(Builtin::void_);
      QualType type = placeholder;
      auto kind = ast::HandlerKind::invalid;
      u32 local = ~0u;
      u32 exception_object = ~0u;
      ast::Child parameter{};
      if (accept(Tk::ellipsis)) {
        kind = ast::HandlerKind::catch_all;
        catch_all_at = at;
      } else {
        u32 declaration_at = pos();
        DeclAttributes catch_attrs;
        skip_attributes(&catch_attrs, attr_std | attr_gnu, nullptr, /*annotation_type_context=*/true);
        DeclSpec spec = decl_specifiers(/*in_type_id=*/true);
        Declarator d = declarator(spec.type, /*abstract=*/true, /*typedef_=*/false, /*conversion=*/false,
                                  NamedExceptionSpec::ordinary, /*defer_ref_check=*/false,
                                  /*reject_parameter_defaults=*/s_->compatibility() != ast::Compatibility::clang);
        if (catch_attrs.has_any_init_priority() || spec.attributes.has_any_init_priority() ||
            d.attributes.has_any_init_priority()) {
          s_->diag(declaration_at, Diag::attributes_not_allowed);
        }
        if (spec.ok && d.ok) {
          type = d.type;
          if (s_->types().is_array(type)) type = s_->types().pointer(s_->types().rec(type).inner);
          if (s_->types().is_function(type) && !s_->types().is_cvref_function(type))
            type = s_->types().pointer(type);
          if (spec.is_static || spec.is_extern || spec.is_inline || spec.is_typedef ||
              spec.is_constexpr || spec.is_consteval || spec.is_constinit) {
            s_->diag(declaration_at, Diag::invalid_exception_declaration);
          } else if (s_->types().is_cvref_function(type)) {
            s_->diag(declaration_at, Diag::indirection_to_qualified_function, type);
          } else if (s_->check_handler_type(type, declaration_at)) {
            kind = ast::HandlerKind::typed;
          }
          if (kind == ast::HandlerKind::typed && s_->types().is_class(type)) {
            // [except.handle]: a class parameter is copy-initialized from the lvalue
            // designating the exception or its matching base subobject, and is itself an object.
            const auto object_type = sema::Types::unqualified(s_->types().canonical(type));
            const auto source_type = s_->types().lvalue_ref(object_type);
            exception_object = s_->declare_local(s_->no_name(), source_type, 0, declaration_at);
            const Ex source = s_->local_ref(exception_object, declaration_at, declaration_at);
            const Ex init = s_->convert(source, type, declaration_at);
            if (init.ok() && s_->check_destructor_access(type, declaration_at)) {
              local = s_->declare_local(d.named ? d.name : s_->no_name(), type, 0, d.name_at);
              const Ex var = s_->node(ast::LocalVar{local, sema::Sema::at(init, declaration_at), s_->destructor_of(type)},
                                       declaration_at, pos());
              s_->set_local_decl(local, var.id);
              parameter = sema::Sema::at(var, at);
              s_->set_initialized(local);
            } else {
              kind = ast::HandlerKind::invalid;
            }
          }
          if (d.named && local == ~0u) {
            local = s_->declare_local(d.name, type, 0, d.name_at);
            s_->set_initialized(local);
          }
        }
      }
      if (!expect(Tk::r_paren)) kind = ast::HandlerKind::invalid;
      const EntityId enclosing_handler = constructor_handler_;
      if (constructor) constructor_handler_ = s_->local_scope();
      ++s_->handler_depth;  // [expr.await]/2: no await-expression in a handler
      Ex handler_body = compound_in_scope();
      --s_->handler_depth;
      constructor_handler_ = enclosing_handler;
      s_->pop_scope();
      if (kind == ast::HandlerKind::invalid) type = placeholder;
      Ex handler = s_->node(ast::Handler{kind, type, local, exception_object, parameter, sema::Sema::at(handler_body, at)},
                            at, pos());
      handlers.push_back(sema::Sema::at(handler, begin));
    } while (accept(Tk::kw_catch));
    return s_->builder().list(handlers);
  }

  // lambda-expression ([expr.prim.lambda]): its introducer and declarator, read in the enclosing
  // context, then its compound-statement as the body of the closure's function call operator.
  Ex lambda_expression() {
    ++lambdas_parsed_;
    // A lambda in a replayed initializer is read again with it.
    const TemplateArgumentReplayScope initializer(*this, TemplateArgumentReplay::none, /*nested=*/true);
    DisableDependentDecayCopy disable{dependent_decay_copy_body};
    using K = sema::Sema::CaptureSpec::Kind;
    sema::Sema::LambdaSpec spec;
    spec.begin = pos();
    bump();
    bool intro = true;  // still in the lambda-introducer, whose `]` recovery skips first
    bool head = false;  // a generic lambda's template-head was pushed onto the template scopes
    auto fail = [&] {
      if (head) s_->template_scopes.pop_back();
      head = false;
      if (intro) {
        for (int depth = 0; !at_end(); bump()) {
          if (is(Tk::l_square)) ++depth;
          if (is(Tk::r_square) && depth-- == 0) {
            bump();
            break;
          }
          if (is(Tk::semi) || is(Tk::l_brace)) break;
        }
      }
      skip_to_brace_end_of_lambda();
      return Ex{NodeId::none, spec.begin, pos()};
    };
    if (expansion_body_ != ExpansionBody::none) {
      s_->diag(spec.begin, Diag::expansion_entity_unsupported);
      return fail();
    }
    if (in_typedef_linkage_class) {
      s_->diag(spec.begin, Diag::typedef_linkage_class_lambda);
      return fail();
    }
    // lambda-capture ([expr.prim.lambda.capture]): a capture-default, then captures.
    if (!is(Tk::r_square)) spec.has_capture = true;
    if ((is(Tk::equal) || is(Tk::amp)) && (kind(1) == Tk::comma || kind(1) == Tk::r_square)) {
      spec.default_capture = is(Tk::equal) ? 1 : 2;
      bump();
      if (is(Tk::comma)) bump();
    }
    while (!is(Tk::r_square) && !at_end()) {
      sema::Sema::CaptureSpec c;
      c.at = pos();
      if (is(Tk::kw_this)) {
        c.kind = K::this_;
        c.name = s_->world().ins.names.intern("this");
        bump();
      } else if (is(Tk::star) && kind(1) == Tk::kw_this) {
        c.kind = K::star_this;
        c.name = s_->world().ins.names.intern("this");
        bump();
        bump();
      } else {
        bool ref = accept(Tk::amp);
        const u32 ellipsis_at = pos();
        const bool init_pack = accept(Tk::ellipsis);
        if (!is(Tk::identifier)) {
          s_->diag(pos(), Diag::expected_unqualified_id, kind());
          return fail();
        }
        c.at = pos();
        c.name = name_of(tok());
        bump();
        if (!init_pack && is(Tk::ellipsis) && (kind(1) == Tk::comma || kind(1) == Tk::r_square)) {
          // A pack capture `xs...` ([expr.prim.lambda.capture]/17): each element of the pack.
          bump();
          c.kind = ref ? K::ref : K::copy;
          c.pack = true;
          spec.captures.push_back(std::move(c));
          if (!accept(Tk::comma)) break;
          continue;
        }
        if (is(Tk::equal) || is(Tk::l_brace) || is(Tk::l_paren)) {
          // An init-capture: `x = e`, `x{e}`, `x(e)` ([expr.prim.lambda.capture]/6).
          c.kind = ref ? K::init_ref : K::init_copy;
          auto read = [&] { return accept(Tk::equal) ? assignment_expression() : single_auto_initializer(); };
          if (init_pack) {
            const auto before = s_->diag_count();
            bool unexpanded = false;
            auto elements = expandable(read, nullptr, &unexpanded, ellipsis_at);
            if (s_->has_error_since(before)) return fail();
            c.pack = true;
            if (!unexpanded) c.init_elements = std::move(elements);
          } else {
            c.init = read();
            if (!c.init.ok()) return fail();
          }
        } else {
          if (init_pack) {
            s_->diag(pos(), Diag::expected_token, Tk::equal);
            return fail();
          }
          c.kind = ref ? K::ref : K::copy;
          // [expr.prim.lambda.capture]/2: with `&` a simple capture is not by reference, with `=`
          // not by copy.
          if ((spec.default_capture == 2 && ref) || (spec.default_capture == 1 && !ref)) {
            s_->diag(c.at, Diag::capture_redundant, c.name);
            return fail();
          }
          c.source = s_->capture_source(c.name);
          if (!c.source) {
            s_->diag(c.at, Diag::cannot_capture, c.name);
            return fail();
          }
          c.init = s_->captured(c.source->first, c.source->second, c.name, c.at, c.at + 1);
        }
      }
      spec.captures.push_back(std::move(c));
      if (!accept(Tk::comma)) break;
      if (is(Tk::r_square)) {  // a capture follows a comma ([expr.prim.lambda.capture]/1)
        s_->diag(pos(), Diag::expected_unqualified_id);
        return fail();
      }
    }
    if (!expect(Tk::r_square)) return fail();
    intro = false;
    // A template-parameter-list: a generic lambda ([expr.prim.lambda.general]/2).
    const u16 depth = u16(s_->template_scopes.size());
    struct RestoreHeadConstraints {
      std::vector<ConstId>& constraints;
      std::vector<ConstId> saved;
      ~RestoreHeadConstraints() { constraints = std::move(saved); }
    } restore_head{s_->head_constraints, std::exchange(s_->head_constraints, {})};
    ConstId head_requires = ConstId::none;
    ConstId trailing_requires = ConstId::none;
    std::vector<ConstId> parameter_constraints;
    if (is(Tk::less)) {
      head = true;
      if (!template_head(depth, false)) return fail();
      if (accept(Tk::kw_requires)) {
        const auto at = pos();
        const auto before = s_->diag_count();
        const sema::Sema::LambdaConstraintScope context(*s_, {});
        head_requires = constraint_expression(true, &spec.head_constraint.expression, /*lambda_head=*/true);
        spec.head_constraint.tokens = clause_fp(at, pos());
        if (s_->has_error_since(before)) return fail();
      }
    }
    skip_attributes();
    // lambda-declarator ([expr.prim.lambda.general]): parameters, specifiers, trailing return type;
    // without parameters, it may still have specifiers (C++23).
    if (is(Tk::l_paren) || is(Tk::kw_mutable) || is(Tk::kw_constexpr) || is(Tk::kw_noexcept) || is(Tk::arrow) ||
        is(Tk::kw_static) || is(Tk::kw_consteval)) {
      Suffix ps;
      if (accept(Tk::l_paren)) {
        bool ok = true;
        placeholder_params = true;
        ps = parameters(ok);
        placeholder_params = false;
        if (ps.explicit_object_at) {  // a lambda's explicit object parameter ([expr.prim.lambda.general]/4)
          s_->diag(*ps.explicit_object_at, Diag::not_supported, Tk::kw_this);
          ok = false;
        }
        if (!ok) return fail();
      }
      for (const Param& p : ps.params) {
        QualType t = p.type;
        // A function parameter pack `auto... xs` or `Ts... xs` ([dcl.fct]/23): its pattern.
        const bool pack = s_->types().kind(t) == sema::TypeKind::pack_expansion;
        if (pack) t = s_->types().rec(t).inner;
        // A placeholder parameter declares an invented type parameter of the operator's
        // template-head, appended to it ([expr.prim.lambda.closure]/7, [dcl.fct]/22); a pack's
        // is a template parameter pack.
        if (s_->types().has_placeholder(t)) {
          auto invented = invent_template_parameter(t, pack, p.at, parameter_constraints, !head);
          head = true;
          if (!invented) return fail();
          t = *invented;
        }
        if (pack) t = s_->types().pack_expansion(t);
        spec.params.push_back({p.name, t, p.at});
      }
      spec.variadic = ps.variadic;
      bool constexpr_ = false;
      for (;;) {
        // [expr.prim.lambda.general]/3: each lambda-specifier at most once.
        if ((is(Tk::kw_mutable) && spec.mutable_) || (is(Tk::kw_constexpr) && constexpr_) ||
            (is(Tk::kw_static) && spec.static_)) {
          s_->diag(pos(), Diag::duplicate_specifier, kind());
          return fail();
        }
        if (accept(Tk::kw_mutable)) spec.mutable_ = true;
        else if (accept(Tk::kw_constexpr)) {
          constexpr_ = true;
        } else if (accept(Tk::kw_static)) {
          spec.static_ = true;
        } else if (is(Tk::kw_consteval)) {
          unsupported(pos());
          return fail();
        } else break;
      }
      if (spec.static_ && (spec.has_capture || spec.mutable_)) {
        s_->diag(spec.begin, Diag::static_lambda_specifier_conflict);
        return fail();
      }
      // The rest of the lambda-declarator is in the scope of the init-captures ([basic.scope.lambda])
      // and of the parameters ([basic.scope.param]).
      const auto first_pack = s_->param_pack_count();
      auto declarator_scope = [&] {
        s_->push_scope();
        for (const sema::Sema::CaptureSpec& c : spec.captures) s_->declare_init_capture_in_declarator(c);
        for (const sema::Sema::LambdaParam& p : spec.params)
          if (p.name != s_->no_name()) s_->declare_local(p.name, p.type, sema::local_flag::parameter, p.at, false);
      };
      auto end_declarator_scope = [&] {
        s_->pop_scope();
        s_->discard_param_packs(first_pack);
      };
      // The noexcept-specifier applies to the function call operator ([expr.prim.lambda.closure]/4).
      if (accept(Tk::kw_noexcept)) {
        std::optional<Ex> condition;
        if (accept(Tk::l_paren)) {
          declarator_scope();
          const int saved = std::exchange(angle_, 0);
          Ex e = constant_expression();
          angle_ = saved;
          if (!e.ok() || !expect(Tk::r_paren)) {
            end_declarator_scope();
            return fail();
          }
          condition = e;
        }
        // In a template's definition, a condition that depends on the template's parameters is
        // decided by its instantiations ([except.spec]/13, [temp.inst]). One that depends on a
        // generic lambda's own parameters needs each operator specialization's (#820).
        // Enclosing parameters are those of the heads before the lambda's own; one still unbound
        // (a template's definition, or an enclosing generic lambda's) defers the condition.
        bool enclosing_pattern = false;
        for (std::size_t h = 0; h + (head ? 1 : 0) < s_->template_scopes.size(); ++h)
          for (const ast::TemplateParamSema& p : s_->template_scopes[h])
            if (!s_->template_args.at(p.depth, p.index)) enclosing_pattern = true;
        bool ok = true, dependent = false;
        spec.nonthrowing = noexcept_value(condition, ok, enclosing_pattern ? &dependent : nullptr);
        spec.noexcept_dependent = dependent;
        if (condition) end_declarator_scope();
        if (!ok) return fail();
      }
      skip_attributes();
      if (accept(Tk::arrow)) {
        declarator_scope();
        auto t = trailing_return_type();
        end_declarator_scope();
        if (!t) return fail();
        spec.trailing = *t;
      }
      if (is(Tk::kw_requires)) {
        if (!head) {
          s_->diag(pos(), Diag::not_supported, Tk::kw_requires);
          return fail();
        }
        bump();
        const auto at = pos();
        const auto before = s_->diag_count();
        std::vector<Param> params;
        std::vector<ast::ParamSema> replay;
        for (const auto& p : spec.params) {
          params.push_back({p.type, p.name, p.at});
          replay.push_back({EntityId::none, p.type, p.name, NodeId::none, 0});
        }
        const sema::Sema::LambdaConstraintScope context(*s_, std::span<const ast::ParamSema>(replay));
        trailing_requires = trailing_function_constraint(params, spec.trailing_constraint.expression);
        spec.trailing_constraint.tokens = clause_fp(at, pos());
        if (s_->has_error_since(before)) return fail();
      }
    }
    if (!is(Tk::l_brace)) {
      s_->diag(pos(), Diag::expected_token, Tk::l_brace);
      return fail();
    }
    if (head) {
      spec.head = s_->template_scopes.back();
      auto templates = s_->templates();
      for (ConstId clause : s_->head_constraints)
        spec.constraints = templates.constraint_op(0, spec.constraints, clause);
      spec.constraints = templates.constraint_op(0, spec.constraints, head_requires);
      for (ConstId clause : parameter_constraints)
        spec.constraints = templates.constraint_op(0, spec.constraints, clause);
      spec.constraints = templates.constraint_op(0, spec.constraints, trailing_requires);
    }
    u32 begin = spec.begin;
    if (!s_->open_lambda(std::move(spec))) {
      if (head) s_->template_scopes.pop_back();
      skip_to_brace_end();
      return Ex{NodeId::none, begin, pos()};
    }
    u32 body_begin = pos();
    int saved = std::exchange(angle_, 0);
    const auto body_diagnostics = s_->diag_count();
    Ex body;
    {
      sema::Sema::ImmediateReferenceScope references(*s_, /*allowed=*/false);
      // A non-generic lambda's body is a separate evaluation context from its captures.
      const u32 enclosing_unevaluated = s_->unevaluated;
      const u32 enclosing_decltype = std::exchange(s_->decltype_unevaluated, 0);
      sema::Sema::DefaultSourceScope source(*s_, false);
      if (!head) s_->unevaluated = 0;
      body = compound_statement();
      s_->unevaluated = enclosing_unevaluated;
      s_->decltype_unevaluated = enclosing_decltype;
    }
    angle_ = saved;
    Ex r = s_->close_lambda(body, body_begin, pos());
    if (hard_lambda_body_diagnostics_) {
      // The lambda body is outside the immediate context of substitution.
      for (const auto& diagnostic : std::span(s_->diagnostics()).subspan(body_diagnostics))
        if (!std::ranges::contains(*hard_lambda_body_diagnostics_, diagnostic))
          hard_lambda_body_diagnostics_->push_back(diagnostic);
    }
    if (head) {
      s_->forget_packs(s_->template_scopes.back());
      s_->template_scopes.pop_back();
    }
    return r;
  }
  // After an error in a lambda's introducer or declarator: past its body, if it has one.
  void skip_to_brace_end_of_lambda() {
    int depth = 0;
    while (!at_end()) {
      Tk k = kind();
      if (k == Tk::l_paren || k == Tk::l_square) ++depth;
      if ((k == Tk::r_paren || k == Tk::r_square) && --depth < 0) return;
      if (depth == 0 && (k == Tk::semi || k == Tk::comma)) return;
      if (k == Tk::l_brace) {
        skip_to_brace_end();
        return;
      }
      bump();
    }
  }

  // A substatement that is not a compound-statement has its own block scope ([stmt.pre]).
  Ex substatement(bool barrier = false) {
    if (is(Tk::l_brace)) return compound_statement(barrier);
    s_->push_scope();
    if (barrier) s_->jump_barrier();
    Ex s = statement(false, false, /*immediate_substatement=*/true);
    s_->pop_scope();
    return s;
  }

  Ex statement(bool prefix_attributes = false, bool maybe_unused = false, bool immediate_substatement = false,
               const DeclAttributes& prefix_attrs = {}) {
    deep_enough();  // blocks and the statements they hold nest through here
    u32 begin = pos();
    switch (kind()) {
    case Tk::omp_directive: return openmp_statement(immediate_substatement);
    case Tk::l_brace: return compound_statement();
    case Tk::semi: bump(); return s_->node(ast::ExprStmt{}, begin, pos());
    case Tk::kw_if: return if_statement();
    case Tk::kw_while: return while_statement();
    case Tk::kw_do: return do_statement();
    case Tk::kw_for: return for_statement();
    case Tk::kw_break:
    case Tk::kw_continue: {
      bool brk = is(Tk::kw_break);
      bump();
      expect(Tk::semi);
      if (s_->loop_depth == 0 && (!brk || s_->switches.empty())) {
        s_->diag(begin, brk ? Diag::break_outside_loop : Diag::continue_outside_loop);
        return {NodeId::none, begin, pos()};
      }
      if (brk) return s_->node(ast::Break{}, begin, pos());
      return s_->node(ast::Continue{}, begin, pos());
    }
    case Tk::kw_return: return return_statement();
    case Tk::kw_switch: return switch_statement();
    case Tk::kw_case:
    case Tk::kw_default: return case_label();
    case Tk::kw_goto: return goto_statement();
    case Tk::kw_static_assert: return static_assert_declaration();
    case Tk::kw_namespace:
      if (kind(1) == Tk::identifier && kind(2) == Tk::equal) {
        // A namespace alias in a block ([namespace.alias]).
        NameId alias = name_of(tok(1));
        bump();
        bump();
        bump();
        if (auto ns = namespace_spec()) s_->namespace_alias(alias, *ns, begin + 1);
        expect(Tk::semi);
        return s_->node(ast::ExprStmt{}, begin, pos());
      }
      unsupported(begin);
      skip_statement();
      return {NodeId::none, begin, pos()};
    case Tk::kw_using:
      if (kind(1) == Tk::kw_namespace) {
        // A using-directive in a block ([namespace.udir]).
        bump();
        bump();
        if (auto ns = namespace_spec()) s_->using_directive(*ns);
        expect(Tk::semi);
        return s_->node(ast::ExprStmt{}, begin, pos());
      }
      if (kind(1) == Tk::identifier && kind(past_attributes(2)) == Tk::equal) {
        // An alias-declaration in a block ([dcl.typedef]/2): `using T [[…]] = type-id;`.
        bump();
        NameId n = name_of(tok());
        u32 at = pos();
        bump();
        DeclAttributes alias_attrs = prefix_attrs;
        skip_attributes(&alias_attrs);
        if (alias_attrs.has_any_init_priority()) {
          s_->diag(at, Diag::attributes_not_allowed);
          skip_to_semi();
          return {NodeId::none, begin, pos()};
        }
        bump();
        if (auto t = type_id()) s_->local_type_alias(n, *t, at);
        else {
          skip_to_semi();
          return {NodeId::none, begin, pos()};
        }
        expect(Tk::semi);
        return s_->node(ast::ExprStmt{}, begin, pos());
      }
      if (kind(1) == Tk::identifier || kind(1) == Tk::coloncolon) {
        // A using-declaration in a block ([namespace.udecl]): `using N::x;`.
        bump();
        u32 next = 0;
        auto s = nested_name(0, next);
        if (!s || !lookup_id_ahead(next)) {
          s_->diag(pos(), Diag::not_a_namespace, is(Tk::identifier) ? name_of(tok()) : s_->no_name());
          skip_to_semi();
          return {NodeId::none, begin, pos()};
        }
        for (u32 j = 0; j < next; ++j) bump();
        u32 at = pos();
        if (auto n = lookup_id()) s_->using_declaration(*s, *n, at);
        expect(Tk::semi);
        return s_->node(ast::ExprStmt{}, begin, pos());
      }
      if (kind(1) == Tk::kw_enum && kind(2) == Tk::identifier) {
        // A using-enum-declaration ([enum.udecl]).
        bump();
        bump();
        u32 at = pos();
        NameId n = name_of(tok());
        bump();
        auto t = s_->using_enum_type(n);
        if (!t) s_->diag(at, Diag::not_a_type, n);
        else s_->using_enum(*t, at, n);
        expect(Tk::semi);
        return s_->node(ast::ExprStmt{}, begin, pos());
      }
      unsupported(begin);
      skip_statement();
      return {NodeId::none, begin, pos()};
    case Tk::kw_try: return try_statement();
    case Tk::kw_asm: return asm_declaration();
    case Tk::kw_co_return: return co_return_statement();
    case Tk::kw_template:
      if (kind(1) == Tk::kw_for) return expansion_statement();
      [[fallthrough]];
    case Tk::kw_contract_assert:
      unsupported(begin);
      skip_statement();
      return {NodeId::none, begin, pos()};
    default: break;
    }
    if (past_attributes(0) != 0) {
      // An attribute-specifier-seq appertaining to the statement ([stmt.pre]/1), or GNU
      // attributes (docs/EXTENSIONS.md).
      DeclAttributes merged = prefix_attrs;
      skip_attributes(&merged, attr_std | attr_gnu);
      return statement(/*prefix_attributes=*/true, maybe_unused || merged.maybe_unused, immediate_substatement, merged);
    }
    if (is(Tk::identifier) && kind(1) == Tk::colon) {
      // [stmt.label]: an identifier label.
      NameId n = name_of(tok());
      bump();
      bump();
      if (expansion_body_ != ExpansionBody::none) s_->diag(begin, Diag::expansion_entity_unsupported);
      else s_->define_label(n, begin, maybe_unused);
      Ex st = labeled_statement();
      return s_->node(ast::Label{n, sema::Sema::at(st, begin)}, begin, pos());
    }
    if (starts_declaration(true))
      return declaration_statement(!prefix_attributes, maybe_unused || prefix_attrs.maybe_unused, prefix_attrs);
    Ex e = expression();
    if (!expect(Tk::semi)) skip_to_semi();
    e = s_->discarded(e);
    return s_->node(ast::ExprStmt{sema::Sema::at(e, begin)}, begin, pos());
  }

  void skip_statement() {
    if (is(Tk::l_brace)) {
      int depth = 0;
      do {
        if (is(Tk::l_brace)) ++depth;
        if (is(Tk::r_brace)) --depth;
        bump();
      } while (depth > 0 && !at_end());
      return;
    }
    skip_to_semi();
  }

  // The statement a label labels ([stmt.label]); none when the label ends a compound statement
  // (C++23).
  Ex labeled_statement() { return is(Tk::r_brace) ? Ex{} : statement(false, false, /*immediate_substatement=*/true); }

  // `case constant-expression :` and `default :` ([stmt.label], [stmt.switch]). The value is a
  // converted constant expression of the condition's promoted type ([stmt.switch]/2).
  Ex case_label() {
    u32 begin = pos();
    bool dflt = is(Tk::kw_default);
    bump();
    sema::Sema::SwitchScope* sw = s_->switches.empty() ? nullptr : &s_->switches.back();
    if (!sw) s_->diag(begin, Diag::case_outside_switch, dflt ? Tk::kw_default : Tk::kw_case);
    ast::ConstId value = ast::ConstId::none;
    if (!dflt) {
      Ex e = conditional_expression();
      if (sw && !sw->dependent && e.ok() && !s_->dependent(e)) {
        Ex from = s_->rvalue(e);
        Ex c = s_->convert(e, sw->type, e.begin);
        if (c.ok() && s_->narrows(from, sw->type)) {
          s_->diag(e.begin, Diag::narrowing, from.type(), sw->type);
        } else if (c.ok()) {
          // The case immediate uses the enumeration's underlying integer constant.
          if (s_->types().is_enum(sw->type))
            c = s_->convert_node(s_->rvalue(c), ast::ConversionKind::integral, s_->underlying_of(sw->type));
          sema::Evaluated v = sema::Evaluator(*s_, questions()).evaluate(c);
          if (v.value) value = *v.value;
          else if (!v.dependent) s_->diag(e.begin, Diag::not_constant, v.reason);
        }
      }
      if (value != ast::ConstId::none) {
        if (std::ranges::contains(sw->values, value)) s_->diag(begin, Diag::duplicate_case);
        sw->values.push_back(value);
      }
    } else if (sw) {
      if (sw->has_default) s_->diag(begin, Diag::duplicate_default);
      sw->has_default = true;
    }
    if (!expect(Tk::colon)) {
      skip_statement();
      return {NodeId::none, begin, pos()};
    }
    // [stmt.dcl]/2: the switch jumps here, so no initialization may be bypassed.
    if (sw && sema::Sema::bypasses(sw->initialized, s_->initialized_in_scope())) s_->diag(begin, Diag::jump_past_init);
    if (is(Tk::r_brace) && s_->compatibility() == ast::Compatibility::gcc)
      s_->diag(pos(), Diag::expected_expression);
    Ex st = labeled_statement();
    if (!sw) return st;
    if (dflt) return s_->node(ast::Default{sema::Sema::at(st, begin)}, begin, pos());
    return s_->node(ast::Case{value, sema::Sema::at(st, begin)}, begin, pos());
  }

  // A substatement of `if constexpr` or `if consteval`: a goto, case or default label outside it
  // may not jump into it ([stmt.if]/2, /4).
  Ex guarded_substatement() {
    return substatement(/*barrier=*/true);
  }

  // [stmt.goto]
  Ex goto_statement() {
    u32 begin = pos();
    bump();
    if (!is(Tk::identifier)) {
      s_->diag(pos(), Diag::expected_unqualified_id);
      skip_to_semi();
      return {NodeId::none, begin, pos()};
    }
    NameId n = name_of(tok());
    bump();
    if (!expect(Tk::semi)) skip_to_semi();
    s_->use_label(n, begin);
    return s_->node(ast::Goto{n}, begin, pos());
  }

  // [stmt.switch]: `switch ( init-statement_opt condition ) statement`. The init-statement's and
  // the condition's names are in scope in the statement, and not redeclared in its outermost
  // block ([basic.scope.block]/2).
  Ex switch_statement() {
    u32 begin = pos();
    bump();
    s_->push_scope();
    s_->guard_scope();
    Condition c = condition(true, CondKind::switch_);
    sema::Sema::SwitchScope sw;
    sw.dependent = !c.value.ok() || s_->dependent(c.value);
    if (!sw.dependent) sw.type = c.value.type();
    sw.initialized = s_->initialized_in_scope();
    s_->switches.push_back(std::move(sw));
    Ex body = substatement();
    s_->switches.pop_back();
    s_->pop_scope();
    return s_->node(ast::Switch{sema::Sema::at(c.init, begin), sema::Sema::at(c.node, begin), sema::Sema::at(body, begin)},
                    begin, pos());
  }

  // [stmt.if]
  Ex if_statement() {
    u32 begin = pos();
    bump();
    if (is(Tk::kw_consteval) || (is(Tk::exclaim) && kind(1) == Tk::kw_consteval)) return if_consteval(begin);
    if (is(Tk::kw_constexpr)) return if_constexpr(begin);
    if (is(Tk::exclaim)) {
      unsupported(pos());
      skip_statement();
      return {NodeId::none, begin, pos()};
    }
    s_->push_scope();  // [stmt.pre]: the condition's scope covers both substatements
    s_->guard_scope();
    Condition c = condition(true);
    Ex then_ = substatement();
    Ex else_;
    if (accept(Tk::kw_else)) else_ = substatement();
    s_->pop_scope();
    return s_->node(ast::If{sema::Sema::at(c.init, begin), sema::Sema::at(c.node, begin), sema::Sema::at(then_, begin),
                            sema::Sema::at(else_, begin)},
                    begin, pos());
  }

  // `if constexpr ( condition ) statement else statement` ([stmt.if]/2): the condition is a
  // constant expression contextually converted to bool. While it is value-dependent (a template's
  // definition) both branches are analysed; otherwise only the one it selects is the statement.
  // In a template or expansion instance the discarded branch is not instantiated.
  // Outside templates it is checked, but neither emits code nor demands anything.
  Ex if_constexpr(u32 begin) {
    bump();  // constexpr
    s_->push_scope();
    s_->guard_scope();
    if (!expect(Tk::l_paren)) {
      s_->pop_scope();
      skip_statement();
      return {NodeId::none, begin, pos()};
    }
    Condition c;
    if (init_statement_ahead()) c.init = init_statement();
    std::size_t diags = s_->diag_count();
    c.node = condition_operand(CondKind::boolean, c.value);
    expect(Tk::r_paren);
    std::optional<bool> take;
    if (c.node.ok() && c.value.ok() && !s_->dependent(c.value) && !s_->has_error_since(diags)) {
      sema::Evaluated v = sema::Evaluator(*s_, questions()).evaluate(c.value);
      if (v.value) take = s_->world().values.as_signed(*v.value) != 0;
      else if (!v.dependent) s_->diag(c.value.begin, Diag::not_constant, v.reason);
    }
    if (!take) {  // dependent, or in error: both branches, as an ordinary `if`
      // Which branch returns is known only to an instantiation: neither deduces a placeholder
      // return type here ([dcl.spec.auto.general]/12).
      ++s_->no_return_deduction;
      Ex then_ = guarded_substatement();
      Ex else_;
      if (accept(Tk::kw_else)) else_ = guarded_substatement();
      --s_->no_return_deduction;
      s_->pop_scope();
      return s_->node(ast::If{sema::Sema::at(c.init, begin), sema::Sema::at(c.node, begin), sema::Sema::at(then_, begin),
                              sema::Sema::at(else_, begin)},
                      begin, pos());
    }
    auto discarded = [&] {
      if (s_->instantiating() || expansion_body_ == ExpansionBody::instance) return skip_substatement();
      std::size_t n = s_->demands.size();
      // Its return statements deduce nothing: a discarded statement's are not used ([stmt.if]/2).
      ++s_->no_return_deduction;
      guarded_substatement();
      --s_->no_return_deduction;
      s_->demands.resize(n);
    };
    Ex kept;
    if (*take) kept = guarded_substatement();
    else discarded();
    if (accept(Tk::kw_else)) {
      if (*take) discarded();
      else kept = guarded_substatement();
    }
    s_->pop_scope();
    // Initialization precedes the selected arm, and its objects remain in scope through the arm
    // ([stmt.if], [stmt.pre]). This also retains them when the conditional has no selected arm.
    std::vector<ast::Child> stmts;
    if (c.init.ok()) stmts.push_back(sema::Sema::at(c.init, begin));
    if (auto declaration = s_->as<ast::CondDecl>(c.node)) {
      Ex decl = s_->node(ast::DeclStmt{s_->builder().list(std::span(&declaration->var, 1))}, c.node.begin, c.node.end);
      stmts.push_back(sema::Sema::at(decl, begin));
    }
    if (stmts.empty() && kept.ok()) return kept;
    if (kept.ok()) stmts.push_back(sema::Sema::at(kept, begin));
    return s_->node(ast::Compound{s_->builder().list(stmts)}, begin, pos());
  }
  // Past a statement, unanalysed: a discarded statement of an instantiation ([stmt.if]/2).
  void skip_substatement() {
    auto parens = [&] {
      if (!is(Tk::l_paren)) return;
      int depth = 0;
      do {
        if (is(Tk::l_paren)) ++depth;
        if (is(Tk::r_paren)) --depth;
        bump();
      } while (depth > 0 && !at_end());
    };
    if (u32 n = past_attributes(0); n != 0)
      for (u32 j = 0; j < n; ++j) bump();
    if (is(Tk::kw_template) && kind(1) == Tk::kw_for) bump();
    // A labeled statement: past its labels ([stmt.label]).
    if ((is(Tk::identifier) || is(Tk::kw_default)) && kind(1) == Tk::colon) {
      bump();
      bump();
      if (!is(Tk::r_brace)) skip_substatement();
      return;
    }
    if (is(Tk::kw_case)) {
      int depth = 0;
      while (!at_end() && !(depth == 0 && is(Tk::colon))) {
        if (is(Tk::l_paren) || is(Tk::l_square)) ++depth;
        if (is(Tk::r_paren) || is(Tk::r_square)) --depth;
        bump();
      }
      accept(Tk::colon);
      if (!is(Tk::r_brace)) skip_substatement();
      return;
    }
    switch (kind()) {
    case Tk::l_brace: skip_statement(); return;
    case Tk::kw_try:
      bump();
      if (is(Tk::l_brace)) skip_statement();
      while (accept(Tk::kw_catch)) {
        parens();
        if (is(Tk::l_brace)) skip_statement();
      }
      return;
    case Tk::kw_if:
      bump();
      while (is(Tk::kw_constexpr) || is(Tk::exclaim) || is(Tk::kw_consteval)) bump();
      parens();
      skip_substatement();
      if (accept(Tk::kw_else)) skip_substatement();
      return;
    case Tk::kw_for:
    case Tk::kw_while:
    case Tk::kw_switch:
      bump();
      parens();
      skip_substatement();
      return;
    case Tk::kw_do:
      bump();
      skip_substatement();
      accept(Tk::kw_while);
      parens();
      accept(Tk::semi);
      return;
    default: skip_to_semi(); return;
    }
  }

  // `if !opt consteval compound-statement else statement` ([stmt.if]): the statement after `else`
  // must be a compound statement too ([stmt.if]/4). The branch taken when manifestly constant-evaluated is an immediate
  // function context ([expr.const]).
  Ex if_consteval(u32 begin) {
    bool negated = accept(Tk::exclaim);
    bump();  // consteval
    auto branch = [&](bool immediate) -> Ex {
      if (!is(Tk::l_brace)) {
        s_->diag(pos(), Diag::expected_token, Tk::l_brace);
        skip_statement();
        return {NodeId::none, pos(), pos()};
      }
      s_->immediate_context += immediate;
      Ex b = guarded_substatement();
      s_->immediate_context -= immediate;
      return b;
    };
    Ex then_ = branch(!negated);
    Ex else_;
    if (accept(Tk::kw_else)) else_ = branch(negated);
    return s_->node(ast::IfConsteval{negated, sema::Sema::at(then_, begin), sema::Sema::at(else_, begin)}, begin, pos());
  }

  // After an error inside parentheses: past the `)` and the `;`.
  void skip_rest() {
    skip_to_semi();
    if (accept(Tk::r_paren)) skip_to_semi();
  }

  // An ordinary string literal without a suffix (an asm operand's constraint or a clobber): its
  // text, and the parser past it and the literals concatenated with it; nullopt if there is none.
  std::optional<std::string> asm_string() {
    if (!is(Tk::string_lit)) return std::nullopt;
    const auto& lit = literal();
    if (lit.bad || lit.encoding != lex::Encoding::ordinary || lit.ud_suffix != lex::no_name) return std::nullopt;
    std::string text(lit.units.begin(), lit.units.end());
    bump();
    while (is(Tk::string_lit) && tok().has(lex::tok_flag::continued)) bump();
    return text;
  }

  // [dcl.asm]: an ordinary string and a terminating semicolon. The GNU extended form with an
  // empty template, no output operands, input operands `"constraint"(expression)` and one memory
  // clobber is implicitly volatile: each operand is evaluated in order as a discarded-value
  // expression, then the memory barrier (docs/EXTENSIONS.md, #1121, #1890). An empty template
  // emits no instruction, so the constraints only ask for the operands' values.
  Ex asm_declaration() {
    const u32 begin = pos();
    bump();  // asm
    accept(Tk::kw_volatile);
    if (!expect(Tk::l_paren)) {
      skip_to_semi();
      return {NodeId::none, begin, pos()};
    }
    if (!is(Tk::string_lit)) {
      s_->diag(pos(), Diag::expected_string_literal);
      skip_rest();
      return {NodeId::none, begin, pos()};
    }
    if (literal().encoding != lex::Encoding::ordinary || literal().ud_suffix != lex::no_name) {
      s_->diag(pos(), Diag::unevaluated_string);
      skip_rest();
      return {NodeId::none, begin, pos()};
    }
    const bool empty_template = literal().units.empty();
    const auto text = s_->as<ast::Literal>(primary_expression());
    // The sections after the template: outputs (none supported), inputs, clobbers ("memory").
    u32 separators = 0;
    bool supported = true, memory = false;
    std::vector<Ex> operands;  // each an expression statement of its discarded-value operand
    while (supported) {
      if (is(Tk::colon) || is(Tk::coloncolon)) {
        separators += is(Tk::coloncolon) ? 2 : 1;
        bump();
        continue;
      }
      if (separators == 0 || is(Tk::r_paren)) break;
      if (separators == 2) {  // an input operand; a symbolic name `[name]` is not supported
        if (!asm_string() || !accept(Tk::l_paren)) {
          supported = false;
          break;
        }
        Ex e = expression();
        if (!accept(Tk::r_paren)) {
          supported = false;
          break;
        }
        e = s_->discarded(e);
        operands.push_back(s_->node(ast::ExprStmt{sema::Sema::at(e, e.begin)}, e.begin, e.end));
        if (!accept(Tk::comma) && !is(Tk::colon) && !is(Tk::coloncolon) && !is(Tk::r_paren)) supported = false;
        continue;
      }
      // Output operands, a clobber other than one "memory", and goto labels.
      const std::optional<std::string> clobber = separators == 3 && !memory ? asm_string() : std::nullopt;
      supported = clobber == "memory";
      memory = supported;
    }
    if (separators && (!supported || !text || !empty_template || separators != 3 || !memory || !is(Tk::r_paren))) {
      if (text) s_->diag(begin, Diag::not_supported, Tk::kw_asm);
      skip_to_semi();
      if (accept(Tk::r_paren)) accept(Tk::semi);
      return {NodeId::none, begin, pos()};
    }
    if (!expect(Tk::r_paren)) {
      skip_rest();
      return {NodeId::none, begin, pos()};
    }
    if (!expect(Tk::semi) || !text) return {NodeId::none, begin, pos()};
    if (!separators) return s_->node(ast::Asm{text->value}, begin, pos());
    Ex barrier = s_->node(ast::AsmMemoryBarrier{}, begin, pos());
    if (operands.empty()) return barrier;
    std::vector<ast::Child> stmts;
    for (const Ex& operand : operands) stmts.push_back(sema::Sema::at(operand, begin));
    stmts.push_back(sema::Sema::at(barrier, begin));
    return s_->node(ast::Compound{s_->builder().list(stmts)}, begin, pos());
  }

  // `static_assert ( constant-expression , string-literal opt ) ;` ([dcl.pre]). The condition,
  // contextually converted to bool, must be a constant expression. A false value has no effect
  // in a template definition (P2593).
  Ex static_assert_declaration() {
    u32 begin = pos();
    bump();
    if (!expect(Tk::l_paren)) {
      skip_to_semi();
      return {NodeId::none, begin, pos()};
    }
    sema::Sema::ImmediateReferenceScope references(*s_, /*allowed=*/true);
    Ex e = constant_expression();
    Ex cond = s_->to_bool(e, e.begin);
    sema::ConstId message = sema::ConstId::none;
    if (accept(Tk::comma)) {
      // An unevaluated-string ([lex.string.uneval]): no encoding prefix and no suffix. A message
      // that is a constant expression needs classes (#102).
      if (!is(Tk::string_lit)) {
        s_->diag(pos(), Diag::expected_string_literal);
        skip_rest();
        return {NodeId::none, begin, pos()};
      }
      if (literal().encoding != lex::Encoding::ordinary || literal().ud_suffix != lex::no_name) {
        s_->diag(pos(), Diag::unevaluated_string);
        skip_rest();
        return {NodeId::none, begin, pos()};
      }
      Ex m = primary_expression();
      auto lit = s_->as<ast::Literal>(m);
      if (!lit) {
        skip_rest();
        return {NodeId::none, begin, pos()};
      }
      message = lit->value;
    }
    bool ok = expect(Tk::r_paren);
    if (!expect(Tk::semi)) skip_to_semi();
    if (!cond.ok() || !ok) return {NodeId::none, begin, pos()};
    sema::Evaluated v = sema::Evaluator(*s_, questions()).evaluate(cond);
    const bool template_definition = expansion_body_ == ExpansionBody::pattern || s_->in_template_definition();
    if (v.dependent && (template_definition || s_->templated() || questions().instantiation_gave_up())) {
      // The instantiation checks a dependent condition ([dcl.pre]). Exceeding the nesting limit
      // has already produced a diagnostic.
    } else if (v.dependent) {
      s_->diag(e.begin, Diag::not_constant, sema::reason_unsupported);  // nothing outside a template depends
    } else if (!v.value) {
      if (!v.diagnosed_failure()) s_->diag(e.begin, Diag::not_constant, v.reason);
    } else if (!template_definition && s_->world().values.rec(*v.value).bits == 0) {
      const auto at = s_->diagnostic_location(e.begin);
      const auto kind = message == sema::ConstId::none ? Diag::static_assert_failed : Diag::static_assert_failed_message;
      engine::Diagnostic diagnostic{at, sema::diag_id(kind), {}};
      if (e.width()) diagnostic.range = engine::DiagnosticRange{at, e.width()};
      if (message != sema::ConstId::none) diagnostic.args.push_back(s_->arg(message));
      s_->emit_diagnostic(std::move(diagnostic));
    }
    return s_->node(ast::StaticAssert{sema::Sema::at(cond, begin), message}, begin, pos());
  }

  // A call to a consteval function outside an immediate function context is an immediate
  // invocation ([expr.const.imm], `Sema::immediate_invocation`).
  Ex immediate(Ex call) {
    const auto direct = s_->as<ast::Call>(call);
    ast::EntityId function = ast::EntityId::none;
    if (direct) {
      function = direct->function;
    } else if (auto member = s_->as<ast::MemberCall>(call)) {
      function = member->function;
    } else if (auto sequence = s_->as<ast::OrderedBinary>(call); sequence && sequence->op == ast::OrderedOp::comma) {
      // Sema sequences the discarded receiver before a static call. GCC evaluates the call
      // by itself and preserves the receiver's effects in the containing expression.
      if (auto invocation = s_->as<ast::Call>({sequence->rhs.id})) {
        function = invocation->function;
        if (s_->compatibility() == ast::Compatibility::gcc && !call.glvalue() &&
            s_->ordinary_immediate_member(function, call.type())) {
          Ex result = s_->immediate_invocation({sequence->rhs.id, call.begin + sequence->rhs.at, call.end, invocation->info});
          if (!result.ok()) return result;
          return s_->node(ast::OrderedBinary{call.info, ast::OrderedOp::comma, sequence->lhs,
                                            sema::Sema::at(result, call.begin)}, call.begin, call.end, call.info);
        }
      }
    }
    if (!call.glvalue() && s_->ordinary_immediate_member(function, call.type())) return s_->immediate_invocation(call);
    if (direct && function != ast::EntityId::none && s_->is_consteval(function))
      return s_->immediate_invocation(call);
    return call;
  }

  // A condition ([stmt.pre]) and the init-statement before it, if any: `node` is what the
  // statement holds (the converted value, or a `CondDecl`), `value` the converted value.
  enum class CondKind { boolean, switch_ };
  struct Condition {
    Ex init;
    Ex node;
    Ex value;
  };

  // `( init-statement_opt condition )`, the init-statement only where `with_init` allows one (`if`,
  // `switch`). The value is contextually converted to bool, or for a switch promoted
  // ([stmt.switch]/5).
  Condition condition(bool with_init, CondKind k = CondKind::boolean) {
    Condition c;
    if (!expect(Tk::l_paren)) return c;
    if (with_init && init_statement_ahead()) c.init = init_statement();
    c.node = condition_operand(k, c.value);
    expect(Tk::r_paren);
    return c;
  }

  // The condition itself: an expression, or a declaration of a variable with an initializer
  // ([stmt.pre]/4–/6), whose value is the variable's.
  Ex condition_operand(CondKind k, Ex& value) {
    auto converted = [&](Ex e, u32 at) { return k == CondKind::boolean ? s_->to_bool(e, at) : s_->switch_condition(e, at); };
    DeclAttributes prefix_attrs;
    skip_attributes(&prefix_attrs, attr_std | attr_gnu);  // of the declaration ([stmt.pre]/1)
    if (!condition_declaration_ahead()) {
      Ex e = expression();
      return value = converted(e, e.begin);
    }
    u32 begin = pos();
    DeclSpec spec = decl_specifiers();
    // [stmt.pre]/5: only type-specifiers and `constexpr`.
    if (spec.is_static || spec.is_extern || spec.is_inline || spec.is_typedef || spec.is_consteval || spec.is_constinit) {
      s_->diag(spec.begin, Diag::condition_specifier,
               spec.is_static ? Tk::kw_static : spec.is_extern ? Tk::kw_extern : spec.is_inline ? Tk::kw_inline
               : spec.is_typedef ? Tk::kw_typedef : spec.is_consteval ? Tk::kw_consteval : Tk::kw_constinit);
      skip_param();
      return {NodeId::none, begin, pos()};
    }
    Declarator d = declarator(spec.type, false);
    if (!d.ok || !spec.ok) {
      skip_param();
      return {NodeId::none, begin, pos()};
    }
    if (prefix_attrs.has_any_init_priority() || spec.attributes.has_any_init_priority() ||
        d.attributes.has_any_init_priority()) {
      s_->diag(d.name_at, Diag::attributes_not_allowed);
      skip_param();
      return {NodeId::none, begin, pos()};
    }
    if (s_->types().is_function(d.type) || s_->types().is_array(d.type) || d.unknown_bound) {
      s_->diag(d.name_at, Diag::condition_declarator);
      skip_param();
      return {NodeId::none, begin, pos()};
    }
    sema::Sema::ImmediateReferenceScope references(*s_, s_->constant_reference_context || spec.is_constexpr);
    if (spec.is_constexpr) d.type = s_->types().add_cv(d.type, sema::Cv::const_);
    u32 local = s_->declare_local(d.name, d.type, 0, d.name_at);
    Ex init;
    bool placeholder = s_->types().has_placeholder(d.type);
    if (placeholder && (is(Tk::equal) || is(Tk::l_brace))) {
      std::optional<QualType> replaced;
      init = placeholder_variable(spec, d, local, replaced);
      if (!init.ok() && s_->types().has_placeholder(d.type)) s_->set_local_type(local, s_->builtin(Builtin::dependent));
    } else if (is(Tk::l_brace) || (is(Tk::equal) && kind(1) == Tk::l_brace)) {
      const auto form = accept(Tk::equal) ? sema::Construction::copy_list : sema::Construction::direct_list;
      auto b = braced_init_list();
      if (s_->types().is_reference(d.type) && !s_->types().is_class(s_->types().referee(d.type)) &&
          b->clauses.size() == 1 && !b->clauses[0].list && !b->clauses[0].designated)
        init = s_->bind_reference(b->clauses[0].expr, d.type, b->clauses[0].begin, true);
      else
        init = s_->list_init(d.type, *b, form, /*extend_reference=*/true);
    } else if (accept(Tk::equal)) {
      Ex e = assignment_expression();
      init = s_->types().is_reference(d.type) ? s_->bind_reference(e, d.type, e.begin, true)
                                              : s_->extended_aggregate(s_->convert(e, d.type, e.begin));
    } else {
      expect(Tk::equal);  // [stmt.pre]: a declaration in a condition has an initializer
      skip_param();
      return {NodeId::none, begin, pos()};
    }
    if (!placeholder && !s_->types().is_reference(d.type)) constant_local(local, d.type, spec.is_constexpr, init);
    ast::EntityId dtor = s_->types().is_reference(d.type) ? ast::EntityId::none : s_->destructor_of(d.type);
    record_local_constant_initializer(local, begin, init, spec.is_constexpr);
    Ex var = s_->node(ast::LocalVar{local, sema::Sema::at(init, begin), dtor}, begin, pos());
    s_->set_local_decl(local, var.id);
    if (init.ok() || dtor != ast::EntityId::none) s_->set_initialized(local);
    value = converted(s_->local_ref(local, d.name_at, pos()), d.name_at);
    if (!init.ok() || !value.ok()) return {NodeId::none, begin, pos()};
    return s_->node(ast::CondDecl{sema::Sema::at(var, begin), sema::Sema::at(value, begin)}, begin, pos());
  }

  // Whether the condition declares a variable: what can be a declaration ([stmt.ambig]) and has
  // the initializer one needs, `=` or `{` outside brackets, so `T(1)` is an expression.
  bool condition_declaration_ahead() {
    if (!starts_declaration(true)) return false;
    const bool grouped_auto = is(Tk::kw_auto) && kind(1) == Tk::l_paren;
    bool parameter_clause = false;
    if (grouped_auto) {
      const u32 after = past_parentheses(1);
      // A parenthesized initializer can follow a declaration statement. In a
      // condition it can be a parameter clause only for a grouped indirection.
      if (kind(after) == Tk::l_paren) {
        u32 inner = 2;
        while (kind(inner) == Tk::l_paren) ++inner;
        if ((kind(inner) != Tk::star && kind(inner) != Tk::amp && kind(inner) != Tk::ampamp &&
             !member_pointer_star(inner)) || !params_ahead(after))
          return false;
        parameter_clause = true;
      }
    }
    int depth = 0;
    bool trailing_return = false;
    for (u32 j = 0;; ++j) {
      switch (kind(j)) {
      case Tk::eof: case Tk::semi: return false;
      case Tk::equal: if (depth == 0) return true; break;
      case Tk::l_brace: if (depth == 0) return true; ++depth; break;
      case Tk::arrow:
        if (grouped_auto && depth == 0) {
          if (!parameter_clause || !trailing_return_type_ahead(j + 1))
            return false;
          trailing_return = true;
        }
        break;
      case Tk::l_paren: case Tk::l_square: ++depth; break;
      case Tk::r_paren: case Tk::r_square: case Tk::r_brace:
        // `T x)`: a declaration missing its initializer, which `condition_operand` reports.
        if (depth-- == 0) return j >= 2 && kind(j - 1) == Tk::identifier && kind(j - 2) != Tk::l_paren;
        break;
      default:
        if (grouped_auto && depth == 0 && !trailing_return &&
            (binary_operator(kind(j)) || assignment_operator(kind(j)) ||
            kind(j) == Tk::question || kind(j) == Tk::comma || kind(j) == Tk::period ||
            kind(j) == Tk::plusplus || kind(j) == Tk::minusminus))
          return false;
        break;
      }
    }
  }

  // `using identifier attribute-specifier-seq_opt =`: an alias-declaration ([dcl.pre]).
  bool alias_declaration_ahead() { return kind(1) == Tk::identifier && kind(past_attributes(2)) == Tk::equal; }

  // Whether an init-statement comes before the condition: a `;` before the closing `)`.
  bool init_statement_ahead() const {
    int depth = 0;
    for (u32 j = 0;; ++j) {
      switch (kind(j)) {
      case Tk::eof: return false;
      case Tk::l_paren: case Tk::l_square: case Tk::l_brace: ++depth; break;
      case Tk::r_paren: case Tk::r_square: case Tk::r_brace:
        if (depth-- == 0) return false;
        break;
      case Tk::semi:
        if (depth == 0) return true;
        break;
      default: break;
      }
    }
  }

  // [stmt.pre]: an init-statement is an expression-statement, a simple-declaration or (C++23) an
  // alias-declaration, each with its `;`.
  Ex init_statement() {
    u32 begin = pos();
    if (is(Tk::kw_using) && !alias_declaration_ahead()) {
      s_->diag(begin, Diag::expected_expression);  // [stmt.pre]: not a using-directive or -declaration
      skip_to_semi();
      accept(Tk::semi);
      return {NodeId::none, begin, pos()};
    }
    if (is(Tk::kw_using)) return statement();
    DeclAttributes prefix_attrs;
    const bool no_prefix_attributes = skip_attributes(&prefix_attrs, attr_std | attr_gnu) == 0;  // of the simple-declaration ([dcl.pre]/5)
    if (starts_declaration(true))
      return declaration_statement(no_prefix_attributes, prefix_attrs.maybe_unused, prefix_attrs);
    Ex e = is(Tk::semi) ? Ex{} : s_->discarded(expression());
    if (!expect(Tk::semi)) skip_to_semi();
    return s_->node(ast::ExprStmt{sema::Sema::at(e, begin)}, begin, pos());
  }

  void record_local_constant_initializer(u32 local, u32 declaration, Ex init, bool is_constexpr,
                                         std::span<const Ex> preceding = {}) {
    if (!init.ok()) return;
    const bool reject_escape = is_constexpr && s_->compatibility() != ast::Compatibility::spec;
    const bool check_immediate = s_->needs_immediate_reference_check() || reject_escape;
    QualType target = s_->local(local).type;
    if (s_->types().is_reference(target)) {
      QualType object = s_->types().referee(target);
      const bool function = s_->types().is_function(object);
      if (!is_constexpr && !(function && check_immediate)) return;
      sema::Evaluator evaluator(*s_, questions());
      const auto evaluation = evaluator.evaluate_after(init, preceding, /*reference_initializer=*/true);
      if (!evaluation.value) {
        if (is_constexpr && evaluation.dependent) s_->set_local_value_dependent(local);
        else if (is_constexpr) evaluator.check_local_reference_initializer(init, evaluation);
        return;
      }
      const auto value = *evaluation.value;
      if (function) {
        if (check_immediate && (!reject_escape || s_->check_immediate_initializer(value, init.begin)))
          s_->permit_constant_initializer(declaration, target, value);
        return;
      }
      // A constexpr reference to a complete static object can be named from an enclosing
      // scope without odr-using the reference itself ([basic.def.odr]/5).
      const auto& in = s_->ins();
      if (!in.values.is<ast::VLvalue>(value)) return;
      const auto address = in.values.get<ast::VLvalue>(value);
      if (address.offset || in.seqs.size(address.path) || !in.values.is<ast::VEntity>(address.base)) return;
      auto entity = in.values.get<ast::VEntity>(address.base).entity;
      const auto& referent = s_->world().entities.rec(entity);
      auto& types = s_->types();
      if (referent.kind == sema::EntityKind::variable &&
          sema::Types::unqualified(types.canonical(referent.type)) == sema::Types::unqualified(types.canonical(object)))
        s_->set_local_constant_referent(local, entity);
      return;
    }
    if (!check_immediate) return;
    if (auto value = s_->local_values()[local]) {
      s_->permit_constant_initializer(declaration, target, *value);
    } else if (sema::Types::is_const(target) && !sema::Types::is_volatile(target) &&
               (s_->types().is_integral(target) || s_->types().is_enum(target))) {
      auto v = sema::Evaluator(*s_, questions()).evaluate_after(init, preceding);
      if (v.value) s_->permit_constant_initializer(declaration, target, *v.value);
    }
  }

  // A local usable in constant expressions ([expr.const]): constexpr, or a const integral one
  // with a constant initializer; a constexpr one must have one ([dcl.constexpr]).
  void constant_local(u32 local, QualType t, bool is_constexpr, Ex& init, bool memberwise = false,
                      std::span<const Ex> preceding = {}) {
    if (s_->types().is_reference(t)) return;  // recorded from the initializer's address
    bool usable_kind = sema::Types::is_const(t) && !sema::Types::is_volatile(t) && s_->types().is_integral(t);
    if (!init.ok() || !(is_constexpr || usable_kind)) return;
    sema::Evaluator evaluator(*s_, questions());
    const bool scalar_record = memberwise && s_->as<ast::InitList>(init).has_value();
    // An array of scalars' braced list is evaluated element by element, as a static local's
    // is ([dcl.init.aggr]), and a character array's string literal as its value
    // ([dcl.init.string]); `evaluate` returns only what a function can. (Arrays of records:
    // #1872.)
    const bool scalar_array = s_->types().is_array(t) && !s_->types().is_class(s_->types().innermost_array_element(t)) &&
                              (s_->as<ast::InitList>(init) || s_->as<ast::Literal>(init));
    const bool aggregate = scalar_record || scalar_array ||
                           (s_->is_union(t) && (s_->as<ast::InitList>(init) || s_->as<ast::ValueInit>(init)));
    sema::Evaluated v = aggregate && preceding.empty() ? evaluator.evaluate_initializer(init, /*zero_default=*/false)
                                                      : evaluator.evaluate_after(init, preceding);
    if (v.value) {
      if (is_constexpr && !evaluator.check_constant_destruction(t, *v.value, init.begin)) return;
      if (is_constexpr && (s_->folded_immediate_result != ast::EntityId::none ||
                          s_->compatibility() != ast::Compatibility::spec) &&
          !s_->check_immediate_initializer(*v.value, init.begin)) return;
      s_->set_local_value(local, *v.value);
      if (scalar_record) {
        // The initialization was manifestly constant-evaluated ([expr.const]). Materialize that
        // result, so code generation cannot call a runtime branch of an initializer again.
        const auto fields = s_->list_elements(init);
        const auto values = s_->ins().seqs.elements(s_->ins().values.get<ast::VAggregate>(*v.value).elems);
        std::vector<Ex> literals;
        for (std::size_t i = 0; i < fields.size(); ++i) {
          const Ex& field = fields[i];
          literals.push_back(s_->literal(field.type(), values[i], ast::ValueCategory::prvalue, field.begin, field.end));
        }
        init = s_->list_of(t, std::move(literals), init.begin, init.end);
      }
    } else if (v.dependent) {
      s_->set_local_value_dependent(local);
    } else if (is_constexpr && !v.variable_instantiation_failure) {
      s_->diag(init.begin, Diag::not_constant, v.reason);
    }
  }

  // [stmt.while]
  Ex while_statement() {
    u32 begin = pos();
    bump();
    s_->push_scope();
    s_->guard_scope();
    Condition c = condition(false);
    ++s_->loop_depth;
    Ex body = substatement();
    --s_->loop_depth;
    s_->pop_scope();
    return s_->node(ast::While{sema::Sema::at(c.node, begin), sema::Sema::at(body, begin)}, begin, pos());
  }

  // [stmt.do]
  Ex do_statement() {
    u32 begin = pos();
    bump();
    ++s_->loop_depth;
    Ex body = substatement();
    --s_->loop_depth;
    expect(Tk::kw_while);
    Ex cond;
    if (expect(Tk::l_paren)) {  // [stmt.do]: an expression, never a declaration
      Ex e = expression();
      cond = s_->to_bool(e, e.begin);
      expect(Tk::r_paren);
    }
    expect(Tk::semi);
    return s_->node(ast::Do{sema::Sema::at(body, begin), sema::Sema::at(cond, begin)}, begin, pos());
  }

  void diagnose_openmp_attributes(u32 begin, u32 end);
  struct OpenMpLoopLocals {
    u32 induction;
    std::optional<u32> reduction;
    std::span<const u32> control_inputs;
    std::optional<u32> inner_induction = std::nullopt;
  };
  enum class OpenMpRegion {
    ordinary, parallel, single, sections, scope, masked, task, combined_loop, ordered_loop, ordered,
    concurrent_loop, unroll, simd, concurrent_simd, teams
  };
  enum class OpenMpLoopBinding { none, parallel, teams, thread };
  NodeId openmp_value_operand(NodeId id);
  ast::Child openmp_value_child(ast::Child expression);
  std::optional<u32> openmp_local_ref(NodeId id);
  bool openmp_control_inputs(NodeId id, std::vector<u32>& inputs);
  std::vector<u32> openmp_captures(NodeId root, u32 offset, std::optional<u32> first_local,
                                   std::optional<OpenMpLoopLocals> loop = std::nullopt,
                                   std::span<const u32> private_locals = {}, OpenMpRegion region = OpenMpRegion::ordinary,
                                   std::optional<NameId> critical = std::nullopt);
  bool openmp_has_structured_body(NodeId root);
  EntityId openmp_worker_entity();
  EntityId openmp_runtime_entity(std::string_view name, sema::Builtin result);
  EntityId openmp_runtime_entity(std::string_view name, QualType result, std::span<const QualType> params);
  enum class OpenMpDataConstruct {
    parallel, combined_loop, combined_sections, worksharing_loop, sections, task, taskloop, simd, teams, teams_distribute
  };
  struct OpenMpParallelContext {
    u32 first_local;
    std::span<const u32> private_locals;
  };
  struct OpenMpTaskContext {
    const OpenMpTaskContext* parent;
    u32 first_local;
    std::span<const u32> private_locals;
    std::span<const u32> firstprivate_locals;
    std::optional<u32> reduction;
  };
  struct OpenMpWorkshareContext {
    const OpenMpWorkshareContext* parent;
    std::span<const u32> private_locals;
    std::optional<u32> induction;
    bool concurrent;
  };
  struct OpenMpDataClauses {
    u32 threads = 0;
    u32 teams = 0;
    u32 team_thread_limit = 0;
    std::optional<u32> distribute_chunk;
    bool teams_default_none = false;
    u32 task_count = 0;
    u32 taskloop_grainsize = 0;
    bool nowait = false;
    bool taskloop_nogroup = false;
    std::optional<bool> task_condition;
    std::optional<Ex> parallel_condition;
    bool strict_threads = false;
    std::optional<Ex> parallel_message;
    std::optional<bool> parallel_warning;
    std::optional<Ex> taskloop_immediate;
    std::optional<Ex> task_final;
    std::optional<ast::OpenMpReductionItem> taskloop_reduction;
    std::optional<ast::OpenMpReductionItem> task_in_reduction;
    std::vector<u32> private_locals;
    std::vector<u32> shared_locals;
    std::vector<u32> firstprivate_locals;
    std::vector<u32> lastprivate_locals;
    std::vector<ast::OpenMpDependence> dependences;
  };
  enum class OpenMpUnrollMode { bare, full, partial };
  struct OpenMpUnrollClauses {
    OpenMpUnrollMode mode;
    u32 factor;
    bool fully_unroll = true;
  };
  std::optional<OpenMpUnrollClauses> openmp_unroll_clauses(u32 begin, std::span<const pp::OpenMpToken> clauses);
  bool openmp_unroll_budget(const ast::Red& node, u32 copies);
  std::optional<std::int64_t> openmp_constant_loop_difference(Ex lower, Ex upper);
  std::optional<OpenMpDataClauses> openmp_data_clauses(u32 begin, std::span<const pp::OpenMpToken> clauses,
                                                     OpenMpDataConstruct construct);
  bool openmp_task_dependence(u32 begin, std::span<const pp::OpenMpToken>& clauses,
                              std::vector<ast::OpenMpDependence>& dependences, bool allow_mutex = false);
  bool openmp_task_affinity(u32 begin, std::span<const pp::OpenMpToken>& clauses);
  Ex openmp_scalar_condition(u32 begin, std::span<const pp::OpenMpToken> tokens);
  std::optional<ast::OpenMpReductionItem> openmp_reduction_storage(Ex expression);
  std::optional<ast::OpenMpReductionItem> openmp_task_reduction_item(
      u32 begin, std::span<const pp::OpenMpToken>& tokens);
  bool openmp_task_shared(u32 local) const;
  bool openmp_task_value_type(QualType type) const;
  Ex openmp_workshare_body(Ex init, std::span<const u32> private_locals, bool concurrent);
  Ex openmp_parallel_statement(u32 begin, std::span<const pp::OpenMpToken> clauses, bool sections,
                               std::function_ref<Ex()> parse_body);
  Ex openmp_teams_statement(u32 begin, std::span<const pp::OpenMpToken> clauses, bool distribute);
  Ex openmp_distribute_statement(u32 begin, std::span<const pp::OpenMpToken> clauses);
  Ex openmp_distribute_loop(u32 begin, u32 chunk);
  Ex openmp_statement(bool immediate_substatement);
  Ex openmp_assume_statement(u32 begin, std::span<const pp::OpenMpToken> clauses);
  void openmp_ignored_suffix(u32 begin, Diag warning, std::size_t count);
  Ex openmp_barrier_statement(u32 begin, bool has_operands);
  bool openmp_flush_list(u32 begin, std::span<const pp::OpenMpToken> clauses);
  Ex openmp_flush_statement(u32 begin, std::span<const pp::OpenMpToken> clauses);
  struct OpenMpCanonicalLoopParts {
    u32 induction;
    std::vector<u32> inputs;
    ast::Child initial;
    ast::Child bound;
    ast::Child body;
    bool inclusive;
    u32 step;
  };
  struct OpenMpCanonicalControl {
    u32 induction;
    std::vector<u32> inputs;
    ast::Child loop;
    ast::Child body;
  };
  bool openmp_league_size_query(NodeId id);
  std::optional<u32> openmp_positive_step(NodeId increment, u32 induction);
  std::optional<OpenMpCanonicalLoopParts> openmp_canonical_loop_parts(NodeId root, bool allow_positive_stride,
                                                                     bool allow_league_query = false);
  enum class OpenMpCanonicalForm { unit, league, strided };
  std::optional<OpenMpCanonicalControl> openmp_canonical_control(
      NodeId root, u32 begin, u32 end, OpenMpCanonicalForm form = OpenMpCanonicalForm::unit);
  std::optional<ast::Child> openmp_rectangular_inner(NodeId root);
  struct OpenMpRectangle {
    OpenMpCanonicalControl outer;
    OpenMpCanonicalControl inner;
    u32 inner_begin;
  };
  std::optional<OpenMpRectangle> openmp_rectangular_controls(NodeId root, u32 begin, u32 end);
  std::optional<ast::OpenMpLoopSizes> openmp_transform_sizes(
      std::span<const pp::OpenMpToken> clauses, bool allow_one_dimension);
  Ex openmp_stripe_statement(u32 begin, std::span<const pp::OpenMpToken> clauses);
  Ex openmp_fuse_statement(u32 begin, std::span<const pp::OpenMpToken> clauses);
  Ex openmp_scope_statement(u32 begin, std::span<const pp::OpenMpToken> clauses);
  Ex openmp_flatten_statement(u32 begin, std::span<const pp::OpenMpToken> clauses, u16 unroll_factor = 1);
  Ex openmp_tile_statement(u32 begin, std::span<const pp::OpenMpToken> clauses,
                           OpenMpRegion region = OpenMpRegion::unroll, u32 chunk = 0);
  bool openmp_aligned_items(u32 begin, u32 offset, std::span<const pp::OpenMpToken> operands,
                            std::map<NameId, u32>& aligned);
  Ex openmp_simd_statement(u32 begin, std::span<const pp::OpenMpToken> clauses);
  Ex openmp_collapsed_loop(u32 begin, const OpenMpDataClauses& data,
                           std::span<const std::string_view> lastprivate_names, bool concurrent);
  Ex openmp_task_statement(u32 begin, std::span<const pp::OpenMpToken> clauses, bool taskloop, bool simd = false);
  Ex openmp_taskgroup_body(u32 begin, Ex body, std::optional<ast::OpenMpReductionItem> reduction = std::nullopt);
  Ex openmp_taskwait_statement(u32 begin, std::span<const pp::OpenMpToken> clauses);
  Ex openmp_taskyield_statement(u32 begin, std::span<const pp::OpenMpToken> operands);
  Ex openmp_taskgroup_statement(u32 begin, std::span<const pp::OpenMpToken> clauses);
  Ex openmp_single_statement(u32 begin, std::span<const pp::OpenMpToken> clauses);
  Ex openmp_sections_statement(u32 begin, std::span<const pp::OpenMpToken> clauses);
  Ex openmp_sections_body(u32 begin, const OpenMpDataClauses& data);
  Ex openmp_masked_statement(u32 begin, std::span<const pp::OpenMpToken> clauses);
  Ex openmp_masked_body(u32 begin, int filter, Ex body);
  Ex openmp_masked_combination(u32 begin, std::span<const pp::OpenMpToken> clauses,
                              bool parallel, bool taskloop, bool legacy, bool simd);
  std::optional<u64> openmp_sync_hint(u32 begin, std::span<const pp::OpenMpToken>& clauses);
  Ex openmp_atomic_statement(u32 begin, std::span<const pp::OpenMpToken> clauses, pp::OpenMpMemoryOrder atomic_default);
  Ex openmp_critical_statement(u32 begin, std::span<const pp::OpenMpToken> clauses);
  Ex openmp_ordered_statement(u32 begin, std::span<const pp::OpenMpToken> clauses);

  // [stmt.for]: `for ( init-statement condition_opt ; expression_opt ) statement`.
  Ex for_statement(std::optional<std::span<const u32>> openmp_private = std::nullopt,
                   bool openmp_concurrent = false) {
    u32 begin = pos();
    bump();
    expect(Tk::l_paren);
    s_->push_scope();
    s_->guard_scope();  // [basic.scope.block]/2: the for-init's names are not redeclared in the body
    if (auto r = range_for_ahead()) return range_for(begin, *r);
    Ex init;
    DeclAttributes prefix_attrs;
    const bool no_prefix_attributes = skip_attributes(&prefix_attrs, attr_std | attr_gnu) == 0;  // of a simple-declaration ([dcl.pre]/5)
    if (is(Tk::kw_using)) {
      init = init_statement();  // an alias-declaration (C++23)
    } else if (starts_declaration(true)) {
      init = declaration_statement(no_prefix_attributes, prefix_attrs.maybe_unused, prefix_attrs);
    } else {
      u32 b = pos();
      Ex e = is(Tk::semi) ? Ex{} : s_->discarded(expression());
      expect(Tk::semi);
      init = s_->node(ast::ExprStmt{sema::Sema::at(e, b)}, b, pos());
    }
    Ex cond, value;
    if (!is(Tk::semi)) cond = condition_operand(CondKind::boolean, value);
    expect(Tk::semi);
    Ex inc;
    if (!is(Tk::r_paren)) inc = s_->discarded(expression());  // a discarded-value expression ([stmt.for])
    expect(Tk::r_paren);
    ++s_->loop_depth;
    Ex body = openmp_private ? openmp_workshare_body(init, *openmp_private, openmp_concurrent) : substatement();
    --s_->loop_depth;
    s_->pop_scope();
    return s_->node(ast::For{sema::Sema::at(init, begin), sema::Sema::at(cond, begin), sema::Sema::at(inc, begin),
                             sema::Sema::at(body, begin)},
                    begin, pos());
  }

  // Whether a range-based `for` follows the `(` ([stmt.ranged]): a `:` before the `)`, outside
  // brackets and not a `?:`'s, after at most one `;` (that of an init-statement); with whether
  // there is that init-statement.
  std::optional<bool> range_for_ahead() const {
    int depth = 0, conditionals = 0;
    bool init = false;
    for (u32 j = 0;; ++j) {
      switch (kind(j)) {
      case Tk::eof: return std::nullopt;
      case Tk::kw_enum: case Tk::kw_struct: case Tk::kw_class: case Tk::kw_union:
        // Skip a base-clause or enum-base directly after the type name. An elaborated
        // type followed by a declarator (`struct T& x : range`) still starts a range-for.
        if (depth == 0 && kind(j + 1) == Tk::identifier && kind(j + 2) == Tk::colon) j += 2;
        break;
      case Tk::l_paren: case Tk::l_square: case Tk::l_brace: ++depth; break;
      case Tk::r_paren: case Tk::r_square: case Tk::r_brace:
        if (depth-- == 0) return std::nullopt;
        break;
      case Tk::question: if (depth == 0) ++conditionals; break;
      case Tk::colon:
        if (depth == 0 && conditionals > 0) --conditionals;
        else if (depth == 0) return init;
        break;
      case Tk::semi:
        if (depth == 0) {
          if (init) return std::nullopt;
          init = true;
        }
        break;
      default: break;
      }
    }
  }

  // [stmt.expand]/5: a class with the range-for member pair, or candidates for
  // both ADL-only calls, can be iterating rather than destructuring.
  bool expansion_may_iterate(Ex source) {
    auto& types = s_->types();
    const auto begin_name = s_->ins().names.intern("begin");
    const auto end_name = s_->ins().names.intern("end");
    const auto record = types.class_of(source.type());
    if (s_->find_member(record, begin_name) && s_->find_member(record, end_name)) return true;
    const bool late = s_->instantiating();
    const auto associations = s_->adl_associations(std::span(&source, 1), late, /*ordinary_call=*/!late);
    const auto names = [&](NameId name) {
      for (const auto ns : associations.namespaces)
        if (!questions().adl_functions(ns, name, late).empty()) return true;
      bool found = false;
      s_->for_each_associated_friend(associations, name, late, [&](const ast::DeclSema&) { found = true; });
      return found;
    };
    return names(begin_name) && names(end_name);
  }

  struct ExpansionElement {
    Ex expression;
    Ex initializer;
  };

  struct ExpansionRange {
    Ex declaration;
    std::vector<ExpansionElement> elements;
  };

  struct ExpansionLocal {
    Ex declaration;
    Ex reference;
  };

  std::optional<ExpansionLocal> expansion_local(QualType type, Ex source, bool is_constexpr = false) {
    if (!source.ok()) return std::nullopt;
    const u32 at = source.begin, end = source.end;
    auto& types = s_->types();
    if (types.has_placeholder(type)) {
      const auto deduced = s_->deduce_placeholder(type, source, at);
      if (!deduced) return std::nullopt;
      type = *deduced;
    }
    if (is_constexpr) type = types.add_cv(type, sema::Cv::const_);
    const bool reference = types.is_reference(type);
    Ex init = reference ? s_->bind_reference(source, type, at, /*extend=*/true) : s_->convert(source, type, at);
    if (!init.ok() || (!reference && !s_->check_destructor_access(type, at))) return std::nullopt;
    const auto destructor = reference ? EntityId::none : s_->destructor_of(type);
    const u32 local = s_->declare_local(s_->no_name(), type, 0, at, false);
    const Ex var = s_->node(ast::LocalVar{local, sema::Sema::at(init, at), destructor}, at, end);
    s_->set_local_decl(local, var.id);
    return ExpansionLocal{var, s_->local_ref(local, at, end)};
  }

  // [stmt.expand]/6 determines the distance in one immediate evaluation. The
  // iterator and sentinel need not have the same type or support subtraction.
  std::optional<u64> expansion_distance(ExpansionLocal range, Ex first, Ex last, QualType index) {
    struct RestoreLocals {
      sema::Sema& sema;
      std::size_t first;
      ~RestoreLocals() { sema.discard_local_declarations(first); }
    } restore{*s_, s_->locals().size()};
    const u32 at = range.reference.begin, end = range.reference.end;
    const auto automatic = s_->types().placeholder(false);
    const auto begin = expansion_local(automatic, first);
    const auto sentinel = expansion_local(automatic, last);
    const Ex zero = s_->literal(index, s_->world().values.integer(index, 0), ast::ValueCategory::prvalue, at, end);
    const auto count = expansion_local(index, zero);
    if (!begin || !sentinel || !count) return std::nullopt;
    auto child = [at](Ex e) { return sema::Sema::at(e, at); };
    const Ex condition = s_->to_bool(s_->binary(sema::Sema::BinOp::ne, begin->reference, sentinel->reference, at), at);
    const Ex next = s_->unary(ast::UnaryOp::pre_inc, begin->reference, at, end, at);
    const Ex increment = s_->unary(ast::UnaryOp::pre_inc, count->reference, at, end, at);
    if (!condition.ok() || !next.ok() || !increment.ok()) return std::nullopt;
    const Ex body = s_->node(ast::ExprStmt{child(s_->discarded(increment))}, at, end);
    const Ex loop = s_->node(ast::For{{}, child(condition), child(s_->discarded(next)), child(body)}, at, end);
    const auto declarations = s_->builder().list({child(range.declaration), child(count->declaration),
                                                  child(begin->declaration), child(sentinel->declaration)});
    const std::array preceding{s_->node(ast::DeclStmt{declarations}, at, end), loop};
    const auto distance = sema::Evaluator(*s_, questions()).evaluate_after(count->reference, preceding);
    if (distance.value) return s_->ins().values.get<ast::VInt>(*distance.value).bits.lo;
    if (!distance.diagnosed_failure()) s_->diag(at, Diag::not_constant, distance.reason);
    return std::nullopt;
  }

  std::optional<ExpansionRange> iterating_expansion(Ex source, bool is_constexpr, u32 lookup_at) {
    auto& types = s_->types();
    const u32 at = source.begin, end = source.end;
    if (s_->compatibility() == ast::Compatibility::clang) {
      s_->diag(at, Diag::expansion_iterating_unsupported);
      return std::nullopt;
    }
    // The parenthesized initializer determines decltype(auto), preserving lvalues and xvalues.
    QualType range_type = source.type();
    if (source.glvalue()) {
      range_type = source.cat() == ast::ValueCategory::lvalue ? types.lvalue_ref(range_type) : types.rvalue_ref(range_type);
    } else if (is_constexpr) {
      range_type = types.add_cv(range_type, sema::Cv::const_);
    }
    const auto range = expansion_local(range_type, source);
    if (!range) return std::nullopt;
    const auto cls = types.class_of(source.type());
    const auto begin_name = s_->ins().names.intern("begin"), end_name = s_->ins().names.intern("end");
    const bool member_range = s_->find_member(cls, begin_name) && s_->find_member(cls, end_name);
    const auto endpoint = [&](NameId name) {
      if (member_range) return s_->call(s_->member(range->reference, false, name, end, at, at), {}, end, end);
      return s_->adl_call(name, range->reference, at, end, lookup_at);
    };
    const Ex first = endpoint(begin_name), last = endpoint(end_name);
    if (!first.ok() || !last.ok()) return std::nullopt;
    const QualType index = s_->builtin(s_->world().target.ptrdiff_type);
    const auto count = expansion_distance(*range, first, last, index);
    if (!count) return std::nullopt;
    const QualType automatic = types.placeholder(false);
    const auto begin = expansion_local(automatic, first, is_constexpr);
    if (!begin) return std::nullopt;
    auto child = [at](Ex e) { return sema::Sema::at(e, at); };
    const auto declarations = s_->builder().list({child(range->declaration), child(begin->declaration)});
    ExpansionRange result{s_->node(ast::DeclStmt{declarations}, at, end), {}};
    if (*count == 0) return result;

    ++s_->unevaluated;
    const Ex distance = s_->binary(sema::Sema::BinOp::sub, begin->reference, begin->reference, at);
    --s_->unevaluated;
    if (!distance.ok()) return std::nullopt;
    QualType difference = distance.type();
    if (distance.cat() == ast::ValueCategory::lvalue) difference = types.lvalue_ref(difference);
    if (distance.cat() == ast::ValueCategory::xvalue) difference = types.rvalue_ref(difference);
    for (u64 i = 0; i < *count; ++i) {
      const Ex ordinal = s_->literal(index, s_->world().values.integer(index, i), ast::ValueCategory::prvalue, at, end);
      sema::Braced argument{at, end, {}};
      argument.clauses.push_back({.expr = ordinal, .list = nullptr, .begin = at});
      const Ex offset = s_->list_init(difference, argument);
      if (!offset.ok()) return std::nullopt;
      const Ex advanced = s_->binary(sema::Sema::BinOp::add, begin->reference, offset, at);
      const auto iterator = expansion_local(automatic, advanced, is_constexpr);
      if (!iterator) return std::nullopt;
      const Ex element = s_->unary(ast::UnaryOp::deref, iterator->reference, at, end, at);
      if (!element.ok()) return std::nullopt;
      const Ex declaration = s_->node(ast::DeclStmt{s_->builder().list({child(iterator->declaration)})}, at, end);
      result.elements.push_back({element, declaration});
    }
    return result;
  }

  // Save the destructuring initializer once, including when there are no
  // elements. The hidden reference extends a temporary through every instance.
  std::optional<ExpansionRange> destructuring_expansion(Ex source) {
    auto& types = s_->types();
    const QualType declared = types.rvalue_ref(types.placeholder(false));
    const u32 at = source.begin, end = source.end;
    const auto name = s_->no_name();
    QualType hidden_type;
    Ex init;
    const sema::ClassRec* record = nullptr;
    u64 size = 0;
    if (types.is_class(source.type())) {
      if (!s_->require_complete(source.type(), at)) return std::nullopt;
      auto binding = s_->class_binding(declared, source, std::nullopt, at);
      if (!binding) return std::nullopt;
      if (binding->tuple) {
        s_->diag(at, Diag::expansion_tuple_unsupported);
        return std::nullopt;
      }
      hidden_type = binding->type;
      init = s_->bind_reference(source, hidden_type, at, /*extend=*/true);
      record = binding->record;
      size = record->fields.size();
    } else if (types.is_array(source.type())) {
      size = types.rec(source.type()).bound;
      auto binding = s_->array_binding(declared, source, size, at);
      if (!binding) return std::nullopt;
      std::tie(hidden_type, init) = *binding;
    } else {
      s_->diag(at, Diag::binding_unsupported_type, source.type());
      return std::nullopt;
    }
    if (!init.ok()) return std::nullopt;
    const u32 hidden = s_->declare_local(name, hidden_type, 0, at, false);
    const Ex var = s_->node(ast::LocalVar{hidden, sema::Sema::at(init, at), EntityId::none}, at, end);
    s_->set_local_decl(hidden, var.id);
    s_->set_initialized(hidden);
    const ast::Child vars[] = {sema::Sema::at(var, at)};
    ExpansionRange range{s_->node(ast::DeclStmt{s_->builder().list(vars)}, at, end), {}};
    const Ex object = s_->local_ref(hidden, at, end);
    const QualType index_type = s_->builtin(s_->world().target.ptrdiff_type);
    for (u64 i = 0; i < size; ++i) {
      Ex element;
      QualType binding_type;
      if (record) {
        const auto& field = record->fields[i];
        element = s_->member(object, false, field.name, end, at, at);
        if (!element.ok()) return std::nullopt;
        binding_type = types.is_reference(field.type) ? field.type : element.type();
      } else {
        const Ex index = s_->literal(index_type, s_->world().values.integer(index_type, i),
                                     ast::ValueCategory::prvalue, at, end);
        element = s_->subscript(object, index, end, at);
        if (!element.ok()) return std::nullopt;
        binding_type = element.type();
      }
      if (source.cat() != ast::ValueCategory::lvalue)
        element = s_->static_cast_to(element, types.rvalue_ref(binding_type), at);
      if (!element.ok()) return std::nullopt;
      range.elements.push_back({element, {}});
    }
    return range;
  }

  // The declaration has one copy per instance, deduced separately for
  // heterogeneous elements. Its scope also contains that instance's body.
  Ex expansion_binding(const DeclSpec& spec, const Declarator& d, Ex element, bool pattern,
                       std::span<const Ex> preceding) {
    auto& types = s_->types();
    QualType type = d.type;
    if (types.has_placeholder(type)) {
      if (pattern) type = s_->builtin(Builtin::dependent);
      else if (auto deduced = s_->deduce_placeholder(type, element, element.begin)) type = *deduced;
      else return {};
    }
    if (types.is_void(type)) {
      s_->diag(d.name_at, Diag::void_variable, d.name);
      return {};
    }
    if (spec.is_constexpr) type = types.add_cv(type, sema::Cv::const_);
    const u32 local = s_->declare_local(d.name, type, 0, d.name_at);
    // The body pattern has the declared type but its value comes from each replayed element.
    if (pattern && spec.is_constexpr) s_->set_local_value_dependent(local);
    Ex init;
    EntityId destructor = EntityId::none;
    if (!pattern) {
      init = types.is_reference(type) ? s_->bind_reference(element, type, element.begin, /*extend=*/true)
                                       : s_->convert(element, type, element.begin);
      if (!init.ok()) return {};
      if (!types.is_reference(type)) {
        constant_local(local, type, spec.is_constexpr, init, /*memberwise=*/false, preceding);
        if (!s_->check_destructor_access(type, d.name_at)) return {};
        destructor = s_->destructor_of(type);
      } else if (spec.is_constexpr) {
        record_local_constant_initializer(local, spec.begin, init, true, preceding);
      }
    }
    const Ex var = s_->node(ast::LocalVar{local, sema::Sema::at(init, spec.begin), destructor},
                            spec.begin, d.name_at + 1);
    s_->set_local_decl(local, var.id);
    s_->set_initialized(local);
    const ast::Child vars[] = {sema::Sema::at(var, spec.begin)};
    return s_->node(ast::DeclStmt{s_->builder().list(vars)}, spec.begin, d.name_at + 1);
  }

  // [stmt.expand]: replay the compound-statement at the original offsets, in
  // a fresh scope for each element. An unbound pack keeps one dependent body.
  Ex expansion_statement() {
    const u32 begin = pos();
    bump();  // template
    bump();  // for
    if (!expect(Tk::l_paren)) return {NodeId::none, begin, pos()};
    s_->push_scope();
    const auto header = range_for_ahead();
    Ex init;
    if (header && *header) init = init_statement();
    skip_attributes();
    const DeclSpec spec = decl_specifiers();
    const Declarator d = declarator(spec.type, false);
    bool valid = expect(Tk::colon) && spec.ok && d.ok;
    if (valid && (!d.named || d.qualified || d.unknown_bound || s_->types().is_function(d.type) ||
                  spec.is_static || spec.is_extern || spec.is_inline || spec.is_typedef || spec.is_consteval ||
                  spec.is_constinit || spec.defined_local_type || spec.constrained_auto_at)) {
      s_->diag(spec.begin, Diag::expansion_declaration_unsupported);
      valid = false;
    }
    std::vector<ExpansionElement> elements;
    Ex range;
    bool dependent = s_->types().is_dependent(d.type) && !s_->types().has_placeholder(d.type);
    if (accept(Tk::l_brace)) {
      std::vector<Ex> expressions;
      while (!at_end() && !is(Tk::r_brace)) {
        bool unexpanded = false;
        auto more = expandable([&] { return assignment_expression(); }, nullptr, &unexpanded);
        dependent |= unexpanded;
        for (const Ex& e : more) {
          valid &= e.ok();
          if (e.ok()) dependent |= s_->dependent(e);
        }
        expressions.append_range(more);
        if (!accept(Tk::comma)) break;
      }
      valid = expect(Tk::r_brace) && valid;
      if (dependent) range = s_->dependent_node(expressions, begin, pos());
      else for (const Ex& expression : expressions) elements.push_back({expression, {}});
    } else {
      const Ex source = expression();
      valid &= source.ok();
      if (source.ok()) {
        if (s_->types().is_dependent(source.type())) s_->dependent_calls.push_back(begin);
        dependent |= s_->dependent(source);
        if (dependent) {
          range = source;
        } else if (valid) {
          std::optional<ExpansionRange> expanded;
          if (s_->types().is_class(source.type()) && expansion_may_iterate(source)) {
            expanded = iterating_expansion(source, spec.is_constexpr, begin);
          } else if (spec.is_constexpr) {
            s_->diag(spec.begin, Diag::expansion_declaration_unsupported);
          } else {
            expanded = destructuring_expansion(source);
          }
          if (expanded) {
            range = expanded->declaration;
            elements = std::move(expanded->elements);
          } else {
            valid = false;
          }
        }
      }
    }
    valid = expect(Tk::r_paren) && valid;
    std::vector<ast::Child> bodies;
    if (!is(Tk::l_brace)) {
      expect(Tk::l_brace);
      valid = false;
    } else if (!valid) {
      skip_statement();
    } else {
      const u32 body_at = pos();
      auto parse_instance = [&](const ExpansionElement& element, bool pattern) -> Ex {
        i_ = begin_ + body_at;
        s_->push_scope();
        s_->guard_scope();
        const std::array preceding{range, element.initializer};
        const auto prefix = element.initializer.ok() ? std::span<const Ex>(preceding) : std::span<const Ex>{};
        const Ex declaration = expansion_binding(spec, d, element.expression, pattern, prefix);
        const auto context = pattern ? ExpansionBody::pattern : ExpansionBody::instance;
        const auto outer_expansion = std::exchange(expansion_body_, context);
        ++s_->loop_depth;
        const Ex body = compound_statement(/*barrier=*/true);
        --s_->loop_depth;
        expansion_body_ = outer_expansion;
        s_->pop_scope();
        if (!declaration.ok() || !body.ok()) return {};
        const ast::Child statements[] = {sema::Sema::at(element.initializer, begin),
                                         sema::Sema::at(declaration, begin), sema::Sema::at(body, begin)};
        return s_->node(ast::Compound{s_->builder().list(statements)}, begin, pos());
      };
      if (dependent) {
        const Ex pattern = parse_instance({}, true);
        valid = pattern.ok();
        if (valid) bodies.push_back(sema::Sema::at(pattern, begin));
      } else {
        // Check the pattern before replay. This diagnoses non-dependent errors even if a
        // concrete instance discards the branch or the expansion has no elements.
        const auto first_local = s_->locals().size();
        const auto first_demand = s_->demands.size();
        const auto first_diag = s_->diag_count();
        ++s_->no_return_deduction;
        const Ex pattern = parse_instance({}, true);
        --s_->no_return_deduction;
        s_->discard_local_declarations(first_local);
        s_->demands.resize(first_demand);
        valid = pattern.ok() && !s_->has_error_since(first_diag);
        for (const ExpansionElement& element : elements) {
          if (!valid) break;
          const Ex instance = parse_instance(element, false);
          valid = instance.ok();
          if (valid) bodies.push_back(sema::Sema::at(instance, begin));
        }
      }
    }
    s_->pop_scope();
    if (!valid) return {NodeId::none, begin, pos()};
    return s_->node(ast::ExpansionStmt{sema::Sema::at(init, begin), sema::Sema::at(range, begin),
                                      s_->builder().list(bodies), dependent}, begin, pos());
  }

  // [stmt.ranged]: `for ( init-statement_opt for-range-declaration : for-range-initializer )
  // statement` is the loop the draft expands it to, built from the existing kinds:
  //   { init-statement  auto&& __range = initializer;  auto __begin = begin-expr;  auto __end = end-expr;
  //     for ( ; __begin != __end; ++__begin ) { for-range-declaration = *__begin; statement } }
  // where begin-expr is `__range` for an array, `__range.begin()` for a class whose member lookup
  // finds both `begin` and `end` (P0962), and `begin(__range)` otherwise (as `end`). The for-init
  // scope is open.
  Ex range_for(u32 begin, bool has_init) {
    std::vector<ast::Child> outer;
    if (has_init) {
      Ex init = init_statement();
      if (init.ok()) outer.push_back(sema::Sema::at(init, begin));
    }
    DeclAttributes prefix_attrs;
    skip_attributes(&prefix_attrs, attr_std | attr_gnu);
    u32 dbegin = pos();
    DeclSpec spec = decl_specifiers();
    // [stmt.pre]/5 (as for a condition): only type-specifiers and `constexpr`.
    if (spec.is_static || spec.is_extern || spec.is_inline || spec.is_typedef || spec.is_consteval || spec.is_constinit) {
      s_->diag(spec.begin, Diag::condition_specifier,
               spec.is_static ? Tk::kw_static : spec.is_extern ? Tk::kw_extern : spec.is_inline ? Tk::kw_inline
               : spec.is_typedef ? Tk::kw_typedef : spec.is_consteval ? Tk::kw_consteval : Tk::kw_constinit);
    }
    // A structured binding declaration ([stmt.ranged]/1 for-range-declaration, [dcl.pre]/6).
    std::optional<BindingNames> bindings;
    Declarator d;
    if (is(Tk::l_square) || ((is(Tk::amp) || is(Tk::ampamp)) && kind(1) == Tk::l_square)) {
      bindings = binding_names(spec);
      d.ok = bindings.has_value();
      d.type = spec.type;
    } else {
      d = declarator(spec.type, false);
    }
    if (prefix_attrs.has_any_init_priority() || spec.attributes.has_any_init_priority() ||
        d.attributes.has_any_init_priority()) {
      s_->diag(d.named ? d.name_at : dbegin, Diag::attributes_not_allowed);
      skip_rest();
      s_->pop_scope();
      return {NodeId::none, begin, pos()};
    }
    if (!expect(Tk::colon) || !d.ok || !spec.ok) {
      skip_rest();
      s_->pop_scope();
      return {NodeId::none, begin, pos()};
    }
    Ex range;
    if (is(Tk::l_brace)) {
      // [stmt.ranged]/1: `auto&& __range = braced-init-list;` deduces std::initializer_list<U>
      // ([dcl.type.auto.deduct]/2.1), whose prvalue the reference extends ([class.temporary]/6).
      Ex list = s_->braced_argument(braced_init_list());
      range = s_->dependent(list) ? list : s_->deduced_initializer_list(*s_->braced_list(list));
    } else {
      range = expression();
    }
    expect(Tk::r_paren);
    sema::Types& types = s_->types();
    // In a template's definition, or after an error in the header: the body is analysed with the
    // variable's type as written (dependent if a placeholder), in the guarded scope; an
    // instantiation expands the loop.
    auto finish_dependent = [&](bool ok) -> Ex {
      if (bindings) {
        for (auto [local, name_at] : declare_bindings(spec, *bindings))
          s_->set_local_type(local, s_->builtin(Builtin::dependent));
      } else {
        s_->declare_local(d.name, types.has_placeholder(d.type) ? s_->builtin(Builtin::dependent) : d.type, 0, d.name_at);
      }
      ++s_->loop_depth;
      Ex body = substatement();
      --s_->loop_depth;
      s_->pop_scope();
      if (!ok) return {NodeId::none, begin, pos()};
      if (body.ok()) outer.push_back(sema::Sema::at(body, begin));
      return s_->node(ast::Compound{s_->builder().list(outer)}, begin, pos());
    };
    if (!range.ok()) return finish_dependent(false);
    // If this becomes the nonmember branch, its synthesized calls use the instantiation
    // context as well as the lexical context ([temp.dep.candidate]).
    if (types.is_dependent(range.type())) s_->dependent_calls.push_back(begin);
    if (s_->dependent(range) || (types.is_dependent(d.type) && !types.has_placeholder(d.type))) return finish_dependent(true);
    // auto&& __range = initializer;
    auto hidden = [&](QualType declared, Ex e) -> std::optional<std::pair<u32, Ex>> {
      auto t = s_->deduce_placeholder(declared, e, e.begin);
      if (!t) return std::nullopt;
      u32 l = s_->declare_local(s_->no_name(), *t, 0, e.begin, false);
      Ex init = types.is_reference(*t) ? s_->bind_reference(e, *t, e.begin, true) : s_->convert(e, *t, e.begin);
      if (!init.ok()) return std::nullopt;
      ast::EntityId dtor = types.is_reference(*t) ? ast::EntityId::none : s_->destructor_of(*t);
      Ex var = s_->node(ast::LocalVar{l, sema::Sema::at(init, e.begin), dtor}, e.begin, e.end);
      s_->set_local_decl(l, var.id);
      return std::pair{l, var};
    };
    auto r = hidden(types.rvalue_ref(types.placeholder(false)), range);
    if (!r) return finish_dependent(false);
    auto ref = [&](u32 l) { return s_->local_ref(l, range.begin, range.end); };
    QualType ct = s_->local(r->first).type;
    ct = types.referee(ct);
    // begin-expr and end-expr ([stmt.ranged]/1).
    Ex b, e;
    NameId begin_name = s_->ins().names.intern("begin"), end_name = s_->ins().names.intern("end");
    u32 at = range.begin, to = range.end;
    if (types.is_array(ct)) {
      if (!s_->require_complete(ct, at)) return finish_dependent(false);
      b = s_->rvalue(ref(r->first));
      QualType size = s_->builtin(Builtin::unsigned_long);
      Ex n = s_->literal(size, s_->world().values.integer(size, types.rec(ct).bound), ast::ValueCategory::prvalue, at, to);
      e = s_->binary(sema::Sema::BinOp::add, s_->rvalue(ref(r->first)), n, at);
    } else if (types.is_class(ct) && s_->find_member(types.class_of(ct), begin_name) &&
               s_->find_member(types.class_of(ct), end_name)) {
      b = s_->call(s_->member(ref(r->first), false, begin_name, to, at, at), {}, to, to);
      e = s_->call(s_->member(ref(r->first), false, end_name, to, at, at), {}, to, to);
    } else {
      if (types.is_class(ct) && !s_->require_complete(ct, at)) return finish_dependent(false);
      b = s_->adl_call(begin_name, ref(r->first), at, to, begin);
      e = s_->adl_call(end_name, ref(r->first), at, to, begin);
    }
    auto bv = b.ok() ? hidden(types.placeholder(false), b) : std::nullopt;
    auto ev = e.ok() ? hidden(types.placeholder(false), e) : std::nullopt;
    if (!bv || !ev) return finish_dependent(false);
    ast::Child decls[] = {sema::Sema::at(r->second, begin), sema::Sema::at(bv->second, begin), sema::Sema::at(ev->second, begin)};
    outer.push_back(sema::Sema::at(s_->node(ast::DeclStmt{s_->builder().list(decls)}, at, to), begin));
    Ex cond = s_->to_bool(s_->binary(sema::Sema::BinOp::ne, ref(bv->first), ref(ev->first), at), at);
    Ex inc = s_->discarded(s_->unary(ast::UnaryOp::pre_inc, ref(bv->first), at, to, at));
    // { for-range-declaration = *__begin; statement }: declared in the guarded scope with the
    // init-statement's names, neither is redeclared in the statement's outermost block
    // ([basic.scope.block]/2).
    Ex deref = s_->unary(ast::UnaryOp::deref, ref(bv->first), at, to, at);
    Ex decl;
    if (bindings) {
      // `auto [names] = *__begin;`
      auto names = declare_bindings(spec, *bindings);
      const u32 decl_end = bindings->names.back().second + 1;
      if (deref.ok()) decl = bind_structured(*bindings, names, deref, sema::Construction::copy, at, to, dbegin, decl_end);
      else
        for (auto [local, name_at] : names) s_->set_local_type(local, s_->builtin(Builtin::dependent));
    } else {
      if (spec.is_constexpr) d.type = types.add_cv(d.type, sema::Cv::const_);
      u32 local = s_->declare_local(d.name, d.type, 0, d.name_at);
      Ex init;
      if (deref.ok() && types.has_placeholder(d.type)) {
        if (auto t = s_->deduce_placeholder(d.type, deref, at)) {
          d.type = *t;
          s_->set_local_type(local, d.type);
        } else {
          deref = {};
          s_->set_local_type(local, s_->builtin(Builtin::dependent));  // its uses say nothing more
        }
      }
      if (deref.ok()) init = types.is_reference(d.type) ? s_->bind_reference(deref, d.type, at, true) : s_->convert(deref, d.type, at);
      if (!types.is_reference(d.type)) {
        constant_local(local, d.type, spec.is_constexpr, init);
      } else if (init.ok() && spec.is_constexpr) {
        // A built-in dereference reads the non-constexpr iterator even for a reference.
        // For a class iterator, check the direct call while full evaluation waits for #25.
        if (types.is_pointer(s_->local(bv->first).type)) record_local_constant_initializer(local, dbegin, init, true);
        else sema::Evaluator(*s_, questions()).check_constexpr_call(deref);
      }
      s_->check_destructor_access(d.type, d.name_at);
      ast::EntityId dtor = types.is_reference(d.type) ? ast::EntityId::none : s_->destructor_of(d.type);
      Ex var = s_->node(ast::LocalVar{local, sema::Sema::at(init, dbegin), dtor}, dbegin, d.name_at + 1);
      s_->set_local_decl(local, var.id);
      if (init.ok() || dtor != ast::EntityId::none) s_->set_initialized(local);
      ast::Child loop_var[] = {sema::Sema::at(var, dbegin)};
      if (init.ok()) decl = s_->node(ast::DeclStmt{s_->builder().list(loop_var)}, dbegin, d.name_at + 1);
    }
    ++s_->loop_depth;
    Ex body = substatement();
    --s_->loop_depth;
    s_->pop_scope();
    if (!cond.ok() || !inc.ok() || !decl.ok()) return {NodeId::none, begin, pos()};
    ast::Child inner[] = {sema::Sema::at(decl, begin), sema::Sema::at(body, begin)};
    Ex block = s_->node(ast::Compound{s_->builder().list(std::span(inner, body.ok() ? 2 : 1))}, begin, pos());
    Ex loop = s_->node(ast::For{{}, sema::Sema::at(cond, begin), sema::Sema::at(inc, begin), sema::Sema::at(block, begin)}, begin, pos());
    outer.push_back(sema::Sema::at(loop, begin));
    return s_->node(ast::Compound{s_->builder().list(outer)}, begin, pos());
  }

  // [stmt.return]: the operand copy-initializes the result; a void function may return a void
  // expression.
  // [stmt.return.coroutine]: `co_return expr-or-braced-init-list(opt);`.
  Ex co_return_statement() {
    u32 begin = pos();
    bump();
    std::optional<Ex> operand;
    if (is(Tk::l_brace)) operand = s_->braced_argument(braced_init_list());
    else if (!is(Tk::semi)) operand = expression();
    if (!expect(Tk::semi)) skip_to_semi();
    return s_->co_return_stmt(std::move(operand), begin, pos());
  }

  Ex return_statement() {
    u32 begin = pos();
    s_->note_return(begin);
    bump();
    if (constructor_handler_ != EntityId::none && constructor_handler_ == s_->local_scope()) {
      s_->diag(begin, Diag::return_in_constructor_handler);
      skip_to_semi();
      return {NodeId::none, begin, pos()};
    }
    QualType rt = s_->return_type();
    Ex value;
    const auto finish = [&]() -> Ex {
      if (!expect(Tk::semi)) skip_to_semi();
      // [stmt.return]/6: inspect the binding after conversion, including temporaries from promotions.
      if (value.ok() && s_->types().is_reference(rt) &&
          !s_->check_binding_lifetime(value, false, begin, Diag::return_reference_temporary))
        return {NodeId::none, begin, pos()};
      return s_->node(ast::Return{sema::Sema::at(value, begin)}, begin, pos());
    };
    // A declared return type with a placeholder is deduced from each return ([dcl.spec.auto.general]/3).
    if (s_->deduces_return()) {
      if (is(Tk::l_brace)) {  // [dcl.type.auto.deduct]/2: not from a braced-init-list
        auto b = braced_init_list();
        s_->diag(b->begin, Diag::auto_list, u64(b->clauses.size()));
        if (!expect(Tk::semi)) skip_to_semi();
        return {NodeId::none, begin, pos()};
      }
      std::optional<Ex> e;
      if (!is(Tk::semi)) {
        const auto operand = s_->checks_lambda_result_expression() ? std::optional(pos()) : std::nullopt;
        auto outer = std::exchange(lambda_result_operand_, operand);
        e = expression();
        lambda_result_operand_ = outer;
      }
      auto t = s_->deduce_return(e ? &*e : nullptr, e ? e->begin : begin);
      if (!t || (e && !e->ok())) {
        skip_to_semi();
        return {NodeId::none, begin, pos()};
      }
      rt = *t;
      if (e && e->ok() && !s_->check_destructor_access(rt, begin, Diag::return_unusable_destructor)) {
        skip_to_semi();
        return {NodeId::none, begin, pos()};
      }
      if (e && s_->types().is_void(rt)) value = *e;
      else if (e) value = s_->init_deduced_return(*e, rt);
      return finish();
    }
    if (!is(Tk::semi)) {
      if (is(Tk::l_brace)) {
        // `return {…};` copy-list-initializes the result ([stmt.return]/2).
        auto b = braced_init_list();
        if (s_->types().is_void(rt)) s_->diag(begin, Diag::return_value_in_void);
        else if (s_->check_destructor_access(rt, begin, Diag::return_unusable_destructor))
          value = s_->list_init(rt, *b, sema::Construction::copy_list);
        return finish();
      }
      Ex e = expression();
      if (s_->types().is_void(rt)) {
        if (e.ok() && !s_->types().is_void(e.type()) && !s_->dependent(e)) s_->diag(begin, Diag::return_value_in_void);
        value = e;
      } else if (e.ok() && s_->check_destructor_access(rt, begin, Diag::return_unusable_destructor)) {
        value = s_->init_return(e, rt);
      }
    } else if (!s_->types().is_void(rt) && !s_->types().is_dependent(rt)) {
      s_->diag(begin, Diag::return_missing_value);
    }
    return finish();
  }

  // A block-scope variable's node: a `LocalVar`, or for a static one a `StaticVar`, an entity of its
  // own initialized the first time control passes its declaration ([stmt.dcl]/3), with the
  // constant it is initialized with when its initializer is a constant expression
  // ([basic.start.static]).
  Ex variable_node(const DeclSpec& spec, u32 local, Ex init, ast::EntityId dtor, u32 dbegin) {
    record_local_constant_initializer(local, dbegin, init, spec.is_constexpr);
    if (!spec.is_static) return s_->node(ast::LocalVar{local, sema::Sema::at(init, dbegin), dtor}, dbegin, pos());
    // [expr.await]/2: not in the initializer of a static or thread-local block variable.
    if (s_->last_await_at != ~0u && s_->last_await_at >= dbegin && s_->last_await_at < pos()) {
      s_->diag(s_->last_await_at, Diag::coroutine_static_init, s_->last_await_keyword);
      return {NodeId::none, dbegin, pos()};
    }
    if (s_->types().is_reference(s_->local(local).type)) {
      s_->diag(dbegin, Diag::not_supported, Tk::kw_static);  // a static reference (#367)
      return {NodeId::none, dbegin, pos()};
    }
    s_->static_local(local);
    ast::ConstId value = ast::ConstId::none;
    if (init.ok() && !s_->dependent(init) && !s_->types().is_dependent(s_->local(local).type)) {
      sema::Evaluator evaluator(*s_, questions());
      // A braced list element by element, and a character array's string literal as its value
      // ([dcl.init.string]): `evaluate` returns only what a function can.
      const bool aggregate = s_->as<ast::InitList>(init) ||
                             (s_->types().is_array(init.type()) && s_->as<ast::Literal>(init));
      sema::Evaluated v = aggregate ? evaluator.evaluate_initializer(init) : evaluator.evaluate(init);
      if (v.value) value = *v.value;
      else if (spec.is_constinit && !v.dependent && !v.variable_instantiation_failure)
        s_->diag(init.begin, Diag::not_constant, v.reason);
      else if (s_->compatibility() == ast::Compatibility::gcc && s_->current_function != EntityId::none &&
               !v.dependent && !v.variable_instantiation_failure) {
        // GCC needs the enclosing template's ABI name for a dynamic static guard,
        // including during syntax-only compilation of a specialization.
        const auto entity = s_->world().entities.rec(s_->current_function);
        if (entity.templ != EntityId::none)
          if (auto trait = gcc_signature_transform(s_->world().entities.rec(entity.templ).type))
            s_->diag(dbegin, Diag::gcc_static_guard_transform, s_->ins().names.intern(lex::type_trait_info(*trait).name));
      }
    }
    if (spec.is_constinit && value != ast::ConstId::none)
      if (auto entity = s_->immediate_result_entity(value))
        s_->diag(init.begin, Diag::immediate_address, s_->world().entities.rec(*entity).name);
    s_->permit_constant_initializer(dbegin, s_->local(local).type, value);
    const QualType type = s_->types().canonical(s_->local(local).type);
    const bool const_integral_or_enum = sema::Types::is_const(type) && !sema::Types::is_volatile(type) &&
                                        (s_->types().is_integral(type) || s_->types().is_enum(type));
    const bool usable = value != ast::ConstId::none && (spec.is_constexpr || const_integral_or_enum);
    s_->static_value(local, value == ast::ConstId::none ? std::nullopt : std::optional(value), usable);
    return s_->node(ast::StaticVar{local, sema::Sema::at(init, dbegin), value, dtor, usable}, dbegin, pos());
  }

  // A structured binding declaration's `ref-qualifier_opt [ identifier-list ]` ([dcl.pre]/6):
  // the hidden variable's declared type and the names, not yet declared.
  struct BindingNames {
    QualType declared;
    u32 at = 0;
    std::vector<std::pair<NameId, u32>> names;  // name and token offset
  };

  // Checks the decl-specifiers and reads the ref-qualifier and names. Nullopt after a diagnosis;
  // the caller recovers.
  std::optional<BindingNames> binding_names(const DeclSpec& spec) {
    auto& types = s_->types();
    BindingNames b{spec.type, pos(), {}};
    if (!spec.ok) return std::nullopt;
    if (spec.constrained_auto_at) {
      s_->diag(*spec.constrained_auto_at, Diag::constrained_auto_context);
      return std::nullopt;
    }
    if (types.kind(b.declared) != sema::TypeKind::placeholder || types.rec(b.declared).decltype_auto) {
      s_->diag(b.at, Diag::binding_requires_auto);
      return std::nullopt;
    }
    if (spec.is_static || spec.is_extern || spec.is_inline || spec.is_constexpr || spec.is_constinit ||
        spec.is_consteval || spec.is_typedef) {
      s_->diag(b.at, Diag::not_supported, Tk::l_square);
      return std::nullopt;
    }
    if (accept(Tk::amp)) b.declared = types.lvalue_ref(b.declared);
    else if (accept(Tk::ampamp)) b.declared = types.rvalue_ref(b.declared);
    bump();  // '['
    do {
      if (!is(Tk::identifier)) {
        s_->diag(pos(), Diag::expected_unqualified_id);
        if (is(Tk::r_square)) bump();
        return std::nullopt;
      }
      b.names.emplace_back(name_of(tok()), pos());
      bump();
    } while (accept(Tk::comma));
    if (!expect(Tk::r_square)) return std::nullopt;
    return b;
  }

  // Declares the names of a structured binding, as locals and token offsets.
  std::vector<std::pair<u32, u32>> declare_bindings(const DeclSpec& spec, const BindingNames& b) {
    std::vector<std::pair<u32, u32>> names;
    for (auto [name, name_at] : b.names)
      names.emplace_back(s_->declare_local(name, spec.type, ast::local_flag::structured_binding, name_at), name_at);
    return names;
  }

  // A block-scope structured binding ([dcl.pre], [dcl.struct.bind]).
  Ex structured_binding(const DeclSpec& spec, u32 begin) {
    auto b = binding_names(spec);
    if (!b) {
      skip_to_semi();
      return {NodeId::none, begin, pos()};
    }
    // The names already participate in lookup. Referring to any of them in the
    // initializer is ill-formed ([dcl.struct.bind]/5).
    auto names = declare_bindings(spec, *b);
    auto fail = [&] {
      for (auto [local, name_at] : names) s_->set_local_type(local, s_->builtin(Builtin::dependent));
      skip_to_semi();
      return Ex{NodeId::none, begin, pos()};
    };
    u32 init_at = pos();
    auto form = sema::Construction::copy;
    Ex source;
    if (accept(Tk::equal)) {
      source = assignment_expression();
    } else if (is(Tk::l_paren) || is(Tk::l_brace)) {
      bool brace = is(Tk::l_brace);
      form = brace ? sema::Construction::direct_list : sema::Construction::direct;
      bump();
      source = assignment_expression();
      if (!expect(brace ? Tk::r_brace : Tk::r_paren)) return fail();
    } else {
      s_->diag(b->at, Diag::binding_requires_initializer);
      return fail();
    }
    if (!source.ok()) return fail();
    const u32 init_end = pos();
    if (!expect(Tk::semi)) return fail();
    return bind_structured(*b, names, source, form, init_at, init_end, begin, pos());
  }

  // Initializes the hidden variable of a structured binding from `source` and binds the names
  // ([dcl.struct.bind]): to the elements of an array, to a tuple-like type's `get<i>` results,
  // or to the data members of a class. A dependent initializer gives the names a dependent type;
  // an instantiation binds them.
  Ex bind_structured(const BindingNames& b, std::span<const std::pair<u32, u32>> names, Ex source,
                     sema::Construction form, u32 init_at, u32 init_end, u32 begin, u32 end) {
    auto& types = s_->types();
    const QualType declared = b.declared;
    const u32 at = b.at;
    auto fail = [&] {
      for (auto [local, name_at] : names) s_->set_local_type(local, s_->builtin(Builtin::dependent));
      return Ex{NodeId::none, begin, end};
    };
    std::vector<ast::Child> vars;
    auto append = [&](u32 local, const Ex& value, u32 from, u32 to, ast::EntityId dtor = ast::EntityId::none) {
      Ex var = s_->node(ast::LocalVar{local, sema::Sema::at(value, from), dtor}, from, to);
      s_->set_local_decl(local, var.id);
      s_->set_initialized(local);
      vars.push_back(sema::Sema::at(var, begin));
    };
    if (s_->dependent(source) || types.is_dependent(source.type())) {
      const QualType dependent = s_->builtin(Builtin::dependent);
      append(s_->declare_local(s_->no_name(), dependent, 0, at, false), source, begin, end);
      for (auto [local, name_at] : names) {
        s_->set_local_type(local, dependent);
        append(local, {}, name_at, name_at + 1);
      }
      return s_->node(ast::DeclStmt{s_->builder().list(vars)}, begin, end);
    }

    QualType type;
    Ex init;
    std::optional<sema::Sema::ClassBinding> binding;
    if (types.is_class(source.type())) {
      binding = s_->class_binding(declared, source, names.size(), at);
      if (!binding) return fail();
      type = binding->type;
      const bool reference = types.is_reference(type);
      const bool braced = form == sema::Construction::direct_list;
      if (braced && (reference || !s_->is_aggregate(type))) {
        sema::Braced list{init_at, init_end, {}};
        list.clauses.push_back({source, {}, {}, false, source.begin});
        init = s_->list_init(type, list, form, /*extend_reference=*/true);
      } else if (reference) {
        init = s_->bind_reference(source, type, source.begin, /*extend=*/true);
      } else {
        // For a same-type aggregate element, [dcl.init.list] uses direct-initialization.
        init = s_->extended_aggregate(s_->construct(type, {source}, init_at, init_end, braced ? sema::Construction::direct : form));
      }
      if (!init.ok()) return fail();
    } else {
      auto array = s_->array_binding(declared, source, names.size(), at);
      if (!array) return fail();
      std::tie(type, init) = *array;
    }

    u32 hidden = s_->declare_local(s_->no_name(), type, 0, at, false);
    ast::EntityId dtor = binding && !types.is_reference(type) ? s_->destructor_of(type) : ast::EntityId::none;
    append(hidden, init, begin, end, dtor);
    QualType index_type = s_->builtin(s_->world().target.ptrdiff_type);
    for (u64 i = 0; i < names.size(); ++i) {
      auto [local, name_at] = names[i];
      u32 name_end = name_at + 1;
      if (binding && binding->tuple) {
        // [dcl.struct.bind]/4: a variable of type Ui, `Ti&` for an lvalue initializer and
        // `Ti&&` otherwise, names the bound object as an lvalue of type Ti.
        auto element = s_->tuple_binding_element(hidden, types.referee(type), i, name_at, name_end);
        if (!element) return fail();
        const QualType slot = element->init.cat() == ast::ValueCategory::lvalue ? types.lvalue_ref(element->element)
                                                                                 : types.rvalue_ref(element->element);
        Ex value = s_->bind_reference(element->init, slot, name_at, /*extend=*/true);
        if (!value.ok()) return fail();
        if (types.is_reference(element->element)) s_->set_binding_type(local, element->element);
        else s_->set_local_type(local, slot);
        append(local, value, name_at, name_end);
        continue;
      }
      Ex object = s_->local_ref(hidden, name_at, name_end);
      Ex element;
      if (binding) {
        const auto& field = binding->record->fields[i];
        element = s_->member(object, false, field.name, name_end, name_at, name_at);
        if (!element.ok()) return fail();
        s_->set_binding_type(local, types.is_reference(field.type) ? field.type : element.type());
      } else {
        Ex index = s_->literal(index_type, s_->world().values.integer(index_type, i), ast::ValueCategory::prvalue, name_at, name_end);
        element = s_->subscript(object, index, name_end, name_at);
        s_->set_binding_type(local, element.type());
      }
      append(local, element, name_at, name_end);
    }
    return s_->node(ast::DeclStmt{s_->builder().list(vars)}, begin, end);
  }

  // A directly named class whose spelling has no attributes, alias or computed type.
  bool directly_named_peer_object(QualType type, u32 start, u32 end) {
    if (end == start || !s_->has_peer_automatic_layout(type)) return false;
    const auto spelling = std::span(r_->tokens).subspan(begin_ + start, end - start);
    const auto cls = s_->types().class_of(type);
    const auto& entity = s_->world().entities.rec(cls);
    if (spelling.back().kind != Tk::identifier || name_of(spelling.back()) != entity.name) return false;
    if (spelling.size() == 1) return s_->names_direct_class(entity.name, type);
    if (!s_->has_peer_virtual_layout(type)) return false;
    if (!std::ranges::all_of(spelling, [](const Tok& token) {
          return token.kind == Tk::identifier || token.kind == Tk::coloncolon;
        })) return false;
    const auto cursor = std::exchange(i_, begin_ + start);
    u32 last = 0;
    const auto scope = nested_name(0, last);
    i_ = cursor;
    return scope && scope->ns && *scope->ns == entity.scope && last + 1 == spelling.size();
  }

  Ex anonymous_union_statement(const DeclSpec& spec, u32 begin) {
    const Ex fail{NodeId::none, begin, pos()};
    if (spec.is_typedef) {
      s_->diag(begin, Diag::expected_unqualified_id);
      return fail;
    }
    if (spec.is_constexpr || spec.is_constinit || sema::Types::cv(spec.type) != sema::Cv::none) {
      s_->diag(begin, Diag::not_supported, Tk::kw_union);
      return fail;
    }
    const auto* rec = s_->anonymous_union_record(spec.type, begin);
    if (!rec || !s_->require_valid_object_layout(spec.type, begin)) return fail;
    if (s_->default_deleted(spec.type)) {
      s_->diag(begin, Diag::deleted_constructor, spec.type);
      return fail;
    }
    if (!s_->check_destructor_access(spec.type, begin)) return fail;
    if (rec->fields.empty()) {
      if (!rec->unnamed_bit_fields.empty()) return s_->node(ast::ExprStmt{}, begin, pos());
      s_->diag(begin, Diag::anonymous_union_empty);
      return fail;
    }
    const u32 object = s_->declare_anonymous_union(spec.type, rec->fields, spec.is_static, begin);
    const sema::Sema::DefaultMemberScope defaults(*s_, s_->can_replay_default_members(spec.type));
    const Ex init = s_->has_member_inits(spec.type) ? s_->default_init(spec.type, begin, pos()) : Ex{};
    const EntityId destructor = s_->destructor_of(spec.type);
    const Ex variable = variable_node(spec, object, init, destructor, begin);
    if (!variable.ok()) return variable;
    s_->set_local_decl(object, variable.id);
    if (!spec.is_static && (init.ok() || destructor != EntityId::none)) s_->jump_barrier();
    return s_->node(ast::DeclStmt{s_->builder().list({sema::Sema::at(variable, begin)})}, begin, pos());
  }

  // A block-scope simple-declaration ([stmt.dcl], [dcl.pre]): each declarator is a local
  // variable, in scope from the end of its declarator ([basic.scope.pdecl]).
  Ex declaration_statement(bool no_prefix_attributes, bool maybe_unused = false, const DeclAttributes& prefix_attrs = {}) {
    u32 begin = pos();
    // `class-key identifier ;` declares a class in the block, unless the block has declared it
    // ([dcl.type.elab]/2, [basic.scope.pdecl]/7): a local class.
    if (body && is_class_key(kind()) && declare_class) {
      const u32 after = past_attributes(1);
      if (kind(after) == Tk::identifier && kind(after + 1) == Tk::semi) {
        const NameId n = name_of(tok(after));
        const u32 name_at = begin + after;
        if (expansion_body_ != ExpansionBody::none) {
          s_->diag(name_at, Diag::expansion_entity_unsupported);
        } else if (auto b = s_->innermost_block_type_binding(n)) {
          if (!b->second) s_->diag(name_at, Diag::elaborated_typedef, n);
          else if (!s_->types().is_class(b->first) || s_->is_union_type(b->first) == !(kind() == Tk::kw_union))
            s_->diag(name_at, Diag::conflicting_declaration, n);
        } else {
          declare_class(n, kind(), name_at);
        }
        i_ += after + 2;
        return s_->node(ast::ExprStmt{}, begin, pos());
      }
    }
    deduced_class_ok = true;
    DeclSpec spec = decl_specifiers(false, nullptr, false, false, /*allow_constrained_auto=*/true);
    DeclAttributes decl_attrs = prefix_attrs;
    decl_attrs.merge(spec.attributes);
    if (spec.is_thread_local && !spec.is_extern) spec.is_static = true;  // [basic.stc.thread]/1
    if (expansion_body_ != ExpansionBody::none && (spec.is_static || spec.defined_local_type))
      s_->diag(begin, Diag::expansion_entity_unsupported);
    if (is(Tk::l_square) || ((is(Tk::amp) || is(Tk::ampamp)) && kind(1) == Tk::l_square)) {
      if (decl_attrs.has_any_init_priority()) {
        s_->diag(begin, Diag::attributes_not_allowed);
        skip_to_semi();
        return {NodeId::none, begin, pos()};
      }
      return structured_binding(spec, begin);
    }
    if (spec.is_extern || spec.is_inline) {
      s_->diag(begin, Diag::not_supported, spec.is_extern ? Tk::kw_extern : Tk::kw_inline);
      skip_to_semi();
      return {NodeId::none, begin, pos()};
    }
    if (spec.is_constinit && !spec.is_static) s_->diag(begin, Diag::constinit_automatic);  // [dcl.constinit]/1
    if (spec.is_consteval) {
      s_->diag(begin, Diag::consteval_not_function);
      skip_to_semi();
      return {NodeId::none, begin, pos()};
    }
    // A local type definition may omit its declarators if it introduces a name ([dcl.pre]/5).
    if (spec.defined_local_type && is(Tk::semi)) {
      if (spec.ok && s_->types().is_enum(spec.type)) {
        const auto* enumeration = s_->enum_rec(s_->types().enum_of(spec.type));
        if (enumeration && enumeration->enumerators.empty()) {
          s_->diag(pos(), Diag::expected_declarator);
          spec.ok = false;
        }
      }
      bump();
      if (!spec.ok) return {NodeId::none, begin, pos()};
      if (spec.anonymous_union_variable) return anonymous_union_statement(spec, begin);
      return s_->node(ast::ExprStmt{}, begin, pos());
    }
    if (spec.is_typedef) {
      // Block-scope typedef-names ([dcl.typedef]).
      do {
        Declarator d = declarator(spec.type, false, true);
        if (!d.ok || !spec.ok || !d.named || d.unknown_bound) {
          if (d.ok && d.unknown_bound) s_->diag(d.name_at, Diag::not_supported, Tk::l_square);
          skip_to_semi();
          return {NodeId::none, begin, pos()};
        }
        if (decl_attrs.has_any_init_priority() || d.attributes.has_any_init_priority()) {
          s_->diag(d.name_at, Diag::attributes_not_allowed);
          skip_to_semi();
          return {NodeId::none, begin, pos()};
        }
        if (s_->ins().names.spelling(d.name).starts_with(lex::literal_operator_prefix)) {
          s_->diag(d.name_at, Diag::literal_operator_scope);
          skip_to_semi();
          return {NodeId::none, begin, pos()};
        }
        if (s_->types().has_placeholder(d.type)) {
          s_->diag(d.name_at, Diag::auto_not_allowed);  // [dcl.spec.auto.general]: not in a typedef
          skip_to_semi();
          return {NodeId::none, begin, pos()};
        }
        s_->local_type_alias(d.name, d.type, d.name_at);
      } while (accept(Tk::comma));
      expect(Tk::semi);
      return s_->node(ast::ExprStmt{}, begin, pos());
    }
    std::vector<Ex> vars;
    std::optional<QualType> replaced;  // what the declarators' placeholder deduced ([dcl.type.auto.deduct]/2)
    do {
      u32 dbegin = pos();
      Declarator d = declarator(spec.type, false);
      if (!d.ok || !spec.ok || !constrained_variable_ok(spec, d)) {
        skip_to_semi();
        return {NodeId::none, begin, pos()};
      }
      if (decl_attrs.has_any_init_priority() || d.attributes.has_any_init_priority()) {
        s_->diag(d.name_at, Diag::attributes_not_allowed);
        skip_to_semi();
        return {NodeId::none, begin, pos()};
      }
      if (s_->types().is_function(d.type)) {
        // [dcl.fct.def.general]/2: a function is defined only at namespace or class scope; a
        // block-scope declaration of one is not supported yet.
        if (is(Tk::l_brace)) s_->diag(d.name_at, Diag::function_definition_in_block);
        else s_->diag(d.name_at, Diag::not_supported, Tk::l_paren);
        skip_to_semi();
        return {NodeId::none, begin, pos()};
      }
      if (s_->ins().names.spelling(d.name).starts_with(lex::literal_operator_prefix)) {
        s_->diag(d.name_at, Diag::literal_operator_scope);
        skip_to_semi();
        return {NodeId::none, begin, pos()};
      }
      if (s_->types().is_void(d.type)) {
        s_->diag(d.name_at, Diag::void_variable, d.name);
        skip_to_semi();
        return {NodeId::none, begin, pos()};
      }
      if (!s_->require_concrete_object(d.type, d.name_at)) {
        skip_to_semi();
        return {NodeId::none, begin, pos()};
      }
      Ex peer_init;
      if (no_prefix_attributes && !spec.is_static && !spec.is_constexpr && !spec.is_constinit &&
          !d.qualified && is(Tk::semi) && d.name_at == dbegin && d.name_at + 1 == pos() &&
          directly_named_peer_object(d.type, begin, dbegin))
        peer_init = s_->peer_default_init(d.type, d.name_at, pos());
      if (!peer_init.ok() && (!s_->require_supported_virtual_layout(d.type, d.name_at) ||
                              !s_->require_valid_object_layout(d.type, d.name_at))) {
        skip_to_semi();
        return {NodeId::none, begin, pos()};
      }
      sema::Sema::ImmediateReferenceScope references(*s_, s_->constant_reference_context || spec.is_constexpr || spec.is_constinit);
      // [dcl.constexpr]: a constexpr variable is const.
      if (spec.is_constexpr) d.type = s_->types().add_cv(d.type, sema::Cv::const_);
      const bool replay_defaults = !spec.is_static && s_->can_replay_default_members(d.type);
      const sema::Sema::DefaultMemberScope defaults(*s_, replay_defaults);
      // `char s[] = "…"`: the bound from the literal, null included ([dcl.init.string]/1).
      if (d.unknown_bound && is(Tk::equal) && kind(1) == Tk::string_lit) {
        const u64 n = literal_at(1).units.size() + 1;
        if (!s_->valid_array_extent(d.type, n, d.name_at)) {
          skip_to_semi();
          return {NodeId::none, begin, pos()};
        }
        d.type = s_->types().array(d.type, n);
        d.unknown_bound = false;
      }
      const u16 local_flags = !spec.is_static && s_->ins().names.spelling(d.name) == "_"
                                  ? sema::local_flag::name_independent : 0;
      // A placeholder type, deduced from the initializer ([dcl.type.auto.deduct]); the name is
      // declared first, so that its initializer cannot use it ([dcl.spec.auto.general]/11).
      const u16 align_flags = ast::local_flag::encode_align(spec.attributes.alignas_bytes);
      const u16 combined_flags = static_cast<u16>(local_flags | align_flags);
      if (s_->types().has_placeholder(d.type)) {
        u32 local = s_->declare_local(d.name, d.type, combined_flags, d.name_at);
        if (!maybe_unused && !decl_attrs.maybe_unused && !d.attributes.maybe_unused &&
            !(local_flags & sema::local_flag::name_independent))
          s_->track_unused_local(local, d.name_at);
        Ex init = placeholder_variable(spec, d, local, replaced);
        if (!init.ok()) {
          // Its uses say nothing more ([temp.dep.expr]: as a dependent name would).
          if (s_->types().has_placeholder(s_->local(local).type)) s_->set_local_type(local, s_->builtin(Builtin::dependent));
          skip_to_semi();
          return {NodeId::none, begin, pos()};
        }
        if (!s_->require_concrete_object(d.type, d.name_at) || !s_->require_supported_virtual_layout(d.type, d.name_at) ||
            !s_->require_valid_object_layout(d.type, d.name_at)) {
          skip_to_semi();
          return {NodeId::none, begin, pos()};
        }
        s_->check_destructor_access(d.type, d.name_at);
        ast::EntityId dtor = s_->types().is_reference(d.type) ? ast::EntityId::none : s_->destructor_of(d.type);
        Ex var = variable_node(spec, local, init, dtor, dbegin);
        s_->set_local_decl(local, var.id);
        vars.push_back(var);
        continue;
      }
      u32 local = s_->declare_local(d.name, d.type, combined_flags, d.name_at);
      if (!maybe_unused && !decl_attrs.maybe_unused && !d.attributes.maybe_unused &&
          !(local_flags & sema::local_flag::name_independent))
        s_->track_unused_local(local, d.name_at);
      Ex init;
      bool list = is(Tk::l_brace) || (is(Tk::equal) && kind(1) == Tk::l_brace);
      if (d.unknown_bound && !list) {
        s_->diag(d.name_at, Diag::not_supported, Tk::l_square);  // an array of unknown bound
        skip_to_semi();
        return {NodeId::none, begin, pos()};
      }
      if (list) {
        // List-initialization ([dcl.init.list]): `T x{…}` and `T x = {…}`.
        const auto form = accept(Tk::equal) ? sema::Construction::copy_list : sema::Construction::direct_list;
        auto b = braced_init_list();
        if (d.unknown_bound) {
          u64 n = s_->deduce_bound(d.type, *b);
          if (n == 0) {  // [dcl.init.aggr]/12: an empty list does not give an array a bound
            s_->diag(b->begin, Diag::bound_not_constant);
            return {NodeId::none, begin, pos()};
          }
          if (!s_->valid_array_extent(d.type, n, d.name_at)) {
            skip_to_semi();
            return {NodeId::none, begin, pos()};
          }
          d.type = s_->types().array(d.type, n);
          s_->set_local_type(local, d.type);
        }
        // A reference from one element binds as `= e` does, extending a temporary ([class.temporary]/6).
        if (s_->types().is_reference(d.type) && !s_->types().is_class(s_->types().referee(d.type)) &&
            b->clauses.size() == 1 && !b->clauses[0].list && !b->clauses[0].designated)
          init = s_->bind_reference(b->clauses[0].expr, d.type, b->clauses[0].begin, true);
        else
          init = s_->list_init(d.type, *b, form, /*extend_reference=*/true);
        constant_local(local, d.type, spec.is_constexpr, init, replay_defaults);
      } else if (accept(Tk::equal)) {
        Ex e = assignment_expression();
        if (s_->types().is_array(d.type)) {
          init = s_->convert(e, d.type, e.begin);  // from a string literal ([dcl.init.string])
          constant_local(local, d.type, spec.is_constexpr, init, replay_defaults);
        } else if (s_->types().is_reference(d.type)) {
          // A temporary bound to the reference lives as long as it ([class.temporary]/6).
          init = s_->bind_reference(e, d.type, e.begin, true);
        } else {
          init = s_->extended_aggregate(s_->convert(e, d.type, e.begin));
          constant_local(local, d.type, spec.is_constexpr, init, replay_defaults);
        }
      } else if (is(Tk::l_paren)) {
        // Direct-initialization ([dcl.init.general]): `T x(args)`.
        u32 open = pos();
        bump();
        std::vector<Ex> args;
        if (!is(Tk::r_paren))
          do {
            for (const Ex& x : expandable([&] { return assignment_expression(); }))
              args.push_back(x);
          } while (accept(Tk::comma));
        if (!expect(Tk::r_paren)) {
          skip_to_semi();
          return {NodeId::none, begin, pos()};
        }
        bool memberwise = replay_defaults;
        const bool args_ok = std::ranges::all_of(args, &Ex::ok);
        if (!args_ok) {
          // An expansion or operand error was already diagnosed.
        } else if (s_->compatibility() == ast::Compatibility::gcc && args.size() > 1 &&
                   !s_->types().is_dependent(d.type) && !s_->types().is_class(d.type) && !s_->types().is_array(d.type)) {
          // GCC rejects multi-clause parenthesized scalar/reference initializers eagerly in template definitions.
          s_->diag(open, Diag::not_supported, Tk::l_paren);
        } else if (s_->types().is_dependent(d.type) || s_->any_dependent(args)) {
          init = s_->construct(d.type, std::move(args), open, pos());
        } else if (s_->types().is_class(d.type)) {
          const bool single = args.size() == 1;
          const bool allow_base_copy = !spec.is_constexpr && !s_->immediate_context;
          const bool aggregate_fallback = !spec.is_static &&
              s_->can_parenthesize_aggregate(d.type, args, allow_base_copy);
          if (args.empty() && !s_->has_user_ctors(d.type) && !s_->has_implicit_constructor(d.type)) {
            if (s_->require_complete(d.type, open)) {
              if (s_->default_deleted(d.type)) s_->diag(d.name_at, Diag::deleted_constructor, d.type);
              else init = s_->value_init(d.type, open, pos());
            }
          } else if (aggregate_fallback || s_->has_user_ctors(d.type) || !single) {
            const auto form = aggregate_fallback ? sema::Construction::direct_paren_aggregate
                                                 : sema::Construction::direct;
            init = s_->extended_aggregate(s_->construct(d.type, std::move(args), open, pos(), form));
            memberwise = memberwise || aggregate_fallback;
          } else {
            init = s_->extended_aggregate(s_->convert(args[0], d.type, open));
          }
        } else if (s_->types().is_array(d.type)) {
          s_->diag(open, Diag::not_supported, Tk::l_paren);  // a parenthesized list for an array
        } else if (args.empty()) {
          if (s_->types().is_reference(d.type))
            s_->diag(d.name_at, Diag::reference_uninitialized);  // [dcl.ref]/5
          else
            init = s_->value_init(d.type, open, pos());  // [dcl.init.general]/16.6.2
        } else if (args.size() != 1) {
          s_->diag(open, Diag::not_supported, Tk::l_paren);  // excess elements in scalar/reference initializer
        } else if (s_->types().is_reference(d.type)) {
          init = s_->bind_reference(args[0], d.type, open, true, sema::ReferenceInit::direct);
        } else {
          init = s_->convert(args[0], d.type, open);
        }
        if (init.ok() && (memberwise || spec.is_constexpr || (!s_->types().is_class(d.type) && !s_->types().is_reference(d.type))))
          constant_local(local, d.type, spec.is_constexpr, init, memberwise);
      } else if (peer_init.ok()) {
        init = peer_init;
      } else if (s_->types().is_reference(d.type)) {
        s_->diag(d.name_at, Diag::reference_uninitialized);  // [dcl.ref]/5
      } else if (s_->types().is_dependent(d.type)) {
        init = s_->default_init(d.type, d.name_at, pos());  // checked when the template is instantiated
      } else if (!s_->require_complete(d.type, d.name_at)) {
        // Default-initialization needs a complete object type ([dcl.init.general]).
      } else if (s_->default_deleted(d.type)) {
        s_->diag(d.name_at, Diag::deleted_constructor, d.type);
      } else if (s_->has_member_inits(d.type)) {
        init = s_->default_init(d.type, d.name_at, pos());
        if (spec.is_constexpr || replay_defaults || s_->as<ast::DefaultInit>(init))
          constant_local(local, d.type, spec.is_constexpr, init, replay_defaults);
      } else if (spec.is_constexpr && s_->const_default_constructible(d.type)) {
        // Constant-initialized by its default-initialization ([dcl.constexpr], [expr.const.init]).
        init = s_->default_init(d.type, d.name_at, pos());
        if (init.ok()) constant_local(local, d.type, true, init, false);
      } else if (spec.is_constexpr) {
        s_->diag(d.name_at, Diag::constexpr_uninitialized, d.name);
      } else if (sema::Types::is_const(d.type)) {
        s_->diag(d.name_at, Diag::const_uninitialized, d.name);
      }
      s_->check_destructor_access(d.type, d.name_at);
      // The destructor that ends the variable at scope exit ([stmt.dcl]); a reference has none.
      ast::EntityId dtor = s_->types().is_reference(d.type) ? ast::EntityId::none : s_->destructor_of(d.type);
      Ex var = variable_node(spec, local, init, dtor, dbegin);
      s_->set_local_decl(local, var.id);
      // A jump may bypass a static declaration ([stmt.dcl]/2). Default-initialization that
      // initializes nothing is vacuous ([basic.life]/2).
      if (!spec.is_static && ((init.ok() && !s_->as<ast::DefaultInit>(init)) || dtor != ast::EntityId::none))
        s_->set_initialized(local);
      vars.push_back(var);
    } while (accept(Tk::comma));
    if (!expect(Tk::semi)) skip_to_semi();
    std::vector<ast::Child> cs;
    for (const Ex& v : vars) cs.push_back(sema::Sema::at(v, begin));
    return s_->node(ast::DeclStmt{s_->builder().list(cs)}, begin, pos());
  }

  // [dcl.type.auto.deduct]: a parenthesized or braced auto initializer has one expression.
  Ex single_auto_initializer() {
    Unangle unangle{angle_};
    const u32 open = pos();
    std::vector<Ex> args;
    std::size_t written_clauses = 0;
    if (is(Tk::l_brace)) {
      auto list = braced_init_list(nullptr, &written_clauses);
      for (const auto& clause : list->clauses) {
        if (clause.list || clause.designated) {
          s_->diag(clause.begin, Diag::auto_list, u64(list->clauses.size()));
          return {NodeId::none, open, pos()};
        }
        args.push_back(clause.expr);
      }
    } else {
      bump();
      if (!is(Tk::r_paren))
        do {
          ++written_clauses;
          for (const Ex& x : expandable(
                   [&] { return is(Tk::l_brace) ? s_->braced_argument(braced_init_list()) : assignment_expression(); }))
            args.push_back(x);
        } while (accept(Tk::comma));
      if (!expect(Tk::r_paren)) return {NodeId::none, open, pos()};
    }
    if (!std::ranges::all_of(args, &Ex::ok)) return {NodeId::none, open, pos()};
    if (written_clauses > 1 || args.size() != 1 || s_->is_braced(args.front())) {
      s_->diag(open, Diag::auto_list, u64(written_clauses > 1 ? std::max(args.size(), written_clauses) : args.size()));
      return {NodeId::none, open, pos()};
    }
    return args.front();
  }

  bool constrained_variable_ok(const DeclSpec& spec, const Declarator& d) {
    if (!spec.constrained_auto_at) return true;
    if (d.qualified || s_->types().is_function(d.type) || !s_->types().has_placeholder(d.type)) {
      s_->diag(*spec.constrained_auto_at, Diag::constrained_auto_context);
      return false;
    }
    if (is(Tk::equal) && kind(1) != Tk::l_brace) return true;
    s_->diag(*spec.constrained_auto_at, Diag::constrained_auto_initializer);
    return false;
  }

  // The initializer of block-scope variable `d`, declared as `local` with a placeholder type:
  // `= e`, `(e)` or `{e}` ([dcl.type.auto.deduct]/2), from which its type is deduced, then the
  // variable initialized as one of that type. `replaced` holds what an earlier declarator's
  // placeholder deduced. An invalid `Ex` after a diagnosed error.
  Ex placeholder_variable(const DeclSpec& spec, Declarator& d, u32 local, std::optional<QualType>& replaced) {
    if (s_->types().deduced_class_template(spec.type) != EntityId::none)
      return deduced_class_variable(spec, d, local, replaced);
    u32 at = pos();
    Ex e;
    if (accept(Tk::equal)) {
      if (is(Tk::l_brace)) {
        // `auto x = {…}` deduces std::initializer_list<U> ([dcl.type.auto.deduct]/2.1).
        Ex list = s_->braced_argument(braced_init_list());
        e = s_->dependent(list) ? list : s_->deduced_initializer_list(*s_->braced_list(list));
      } else {
        e = assignment_expression();
      }
    } else if (is(Tk::l_brace) || is(Tk::l_paren)) {
      e = single_auto_initializer();
    } else {
      s_->diag(d.name_at, Diag::auto_uninitialized, d.name);
      return {NodeId::none, at, pos()};
    }
    if (!e.ok()) return e;
    QualType r{};
    auto t = s_->deduce_placeholder(d.type, e, e.begin, &r);
    if (!t) return {NodeId::none, at, pos()};
    if (spec.constrained_auto_at && !s_->check_placeholder_constraint(spec.type, r, *spec.constrained_auto_at))
      return {NodeId::none, at, pos()};
    if (replaced && !s_->types().is_dependent(r) && !s_->types().is_dependent(*replaced) &&
        s_->types().canonical(*replaced) != s_->types().canonical(r)) {
      s_->diag(d.name_at, Diag::auto_inconsistent, d.type, r, *replaced);
      return {NodeId::none, at, pos()};
    }
    replaced = r;
    if (s_->types().is_void(*t)) {
      s_->diag(d.name_at, Diag::void_variable, d.name);
      return {NodeId::none, at, pos()};
    }
    d.type = *t;
    s_->set_local_type(local, d.type);
    Ex init = s_->types().is_reference(d.type) ? s_->bind_reference(e, d.type, e.begin, true)
                                               : s_->extended_aggregate(s_->convert(e, d.type, e.begin));
    constant_local(local, d.type, spec.is_constexpr, init);
    return init;
  }

  // A deduced class type's initializer, read before the type is known: `= e`, `= {…}`, `{…}` or
  // `(…)`, with the form of initialization it performs ([dcl.init.general]).
  struct DeducedInitializer {
    sema::Construction form = sema::Construction::direct;
    std::vector<Ex> args;
    std::unique_ptr<sema::Braced> list;
    u32 open = 0;  // the `(`, `{` or the expression
    bool ok = false;
  };
  DeducedInitializer deduced_initializer() {
    DeducedInitializer r;
    r.open = pos();
    if (accept(Tk::equal)) {
      r.open = pos();
      if (is(Tk::l_brace)) {
        r.form = sema::Construction::copy_list;
        r.list = braced_init_list();
      } else {
        r.form = sema::Construction::copy;
        r.args.push_back(assignment_expression());
      }
    } else if (is(Tk::l_brace)) {
      r.form = sema::Construction::direct_list;
      r.list = braced_init_list();
    } else {
      bump();
      if (!is(Tk::r_paren))
        do {
          for (const Ex& x : expandable([&] { return assignment_expression(); }))
            r.args.push_back(x);
        } while (accept(Tk::comma));
      if (!expect(Tk::r_paren)) return r;
    }
    r.ok = std::ranges::all_of(r.args, [](const Ex& a) { return a.ok(); });
    return r;
  }

  // Block-scope variable `d`, declared as `local` with a placeholder for a deduced class type
  // ([dcl.type.class.deduct]): its initializer read, class template argument deduction gives the
  // type ([over.match.class.deduct]), then the variable is initialized as one of that type.
  // `replaced` holds what an earlier declarator deduced. An invalid `Ex` after a diagnosed error.
  Ex deduced_class_variable(const DeclSpec& spec, Declarator& d, u32 local, std::optional<QualType>& replaced) {
    const u32 at = pos();
    sema::Types& types = s_->types();
    const EntityId templ = types.deduced_class_template(spec.type);
    if (types.deduced_class_template(d.type) != templ) {  // [dcl.type.class.deduct]/1: `cv T` alone
      s_->diag(d.name_at, Diag::class_deduction_declarator, spec.type, d.name);
      return {NodeId::none, at, pos()};
    }
    if (!is(Tk::equal) && !is(Tk::l_brace) && !is(Tk::l_paren)) {
      s_->diag(d.name_at, Diag::class_deduction_uninitialized, d.name);
      return {NodeId::none, at, pos()};
    }
    DeducedInitializer in = deduced_initializer();
    if (!in.ok) return {NodeId::none, at, pos()};
    auto t = s_->deduce_class_type(templ, in.args, in.list.get(), in.form, in.open, pos());
    if (!t) return {NodeId::none, at, pos()};
    if (replaced && !types.is_dependent(*t) && !types.is_dependent(*replaced) &&
        types.canonical(*replaced) != types.canonical(*t)) {
      s_->diag(d.name_at, Diag::class_deduction_inconsistent, d.name, *t, *replaced);
      return {NodeId::none, at, pos()};
    }
    replaced = *t;
    d.type = types.add_cv(*t, sema::Types::cv(d.type));
    s_->set_local_type(local, d.type);
    Ex init;
    if (in.list) {
      init = s_->list_init(d.type, *in.list, in.form, /*extend_reference=*/true);
    } else if (in.form == sema::Construction::copy) {
      init = s_->extended_aggregate(s_->convert(in.args[0], d.type, in.args[0].begin));
    } else if (types.is_dependent(d.type) || s_->any_dependent(in.args)) {
      init = s_->construct(d.type, std::move(in.args), in.open, pos());
    } else {
      const bool aggregate = !spec.is_static &&
          s_->can_parenthesize_aggregate(d.type, in.args, !spec.is_constexpr && !s_->immediate_context);
      if (!aggregate && !s_->has_user_ctors(d.type) && in.args.size() == 1)
        init = s_->extended_aggregate(s_->convert(in.args[0], d.type, in.open));
      else
        init = s_->extended_aggregate(s_->construct(
            d.type, std::move(in.args), in.open, pos(),
            aggregate ? sema::Construction::direct_paren_aggregate : sema::Construction::direct));
    }
    if (!init.ok()) return init;
    constant_local(local, d.type, spec.is_constexpr, init);
    return init;
  }

  // The questions constant evaluation asks (array bounds, constexpr, static_assert); set by the
  // owner.
  void set_questions(sema::Questions& q) {
    q_ = &q;
    s_->constant_of = [this](Ex e) { return sema::Evaluator(*s_, questions()).evaluate(e).value; };
    s_->evaluate_immediate = [this](Ex e) {
      const auto v = sema::Evaluator(*s_, questions()).evaluate_immediate(e);
      return sema::Sema::Evaluation{v.value, v.reason, v.constant, v.function_instantiation_failure,
                                    v.failure_location, v.runtime_argument_call};
    };
  }

  void preserve_lambda_body_diagnostics(std::vector<engine::Diagnostic>& diagnostics) {
    hard_lambda_body_diagnostics_ = &diagnostics;
  }
  sema::Questions& questions() { return *q_; }

private:
  const pp::Region* r_;
  u32 begin_;
  u32 end_;
  u32 i_;
  sema::Sema* s_;
  u32 openmp_ordinal_ = 0;
  const OpenMpParallelContext* openmp_parallel_context_ = nullptr;
  const OpenMpTaskContext* openmp_task_context_ = nullptr;
  bool openmp_simd_region_ = false;
  bool openmp_teams_region_ = false;
  const OpenMpWorkshareContext* openmp_workshare_context_ = nullptr;
  OpenMpLoopBinding openmp_loop_default_binding_ = OpenMpLoopBinding::none;
  sema::Questions* q_ = nullptr;
  LangLinkage linkage_ = LangLinkage::cxx;
  int in_params_ = 0;
  bool parameter_specifiers_ = false;  // the next decl_specifiers reads a parameter's (#1722)
  // A template argument may be in a type inside an unevaluated operand. Its own
  // nested unevaluated operands still do not require immediate invocation.
  std::optional<u32> in_template_value_argument_;  // unevaluated depth where the argument begins
  bool in_template_type_argument_ = false;
  u32 lambdas_parsed_ = 0;
  std::vector<LambdaValueDefault> lambda_value_defaults_;
  std::vector<engine::Diagnostic>* hard_lambda_body_diagnostics_ = nullptr;
  bool in_integral_template_default_ = false;
  bool in_value_template_default_ = false;  // in a non-type template parameter's default
  bool in_type_requirement_ = false;
  std::optional<u32> layout_argument_at_;  // written operator at the start of a replayable argument
  u32 dependent_layout_arguments_ = 0;
  u32 formed_layout_arguments_ = 0;  // replayed layout queries and bounds kept as their `VDepOp` form
  bool reading_array_bound_ = false;  // a declarator's array bound, other than a member's
  TemplateArgumentReplay template_argument_replay_ = TemplateArgumentReplay::none;
  // In a variable template's, static member template's or class template's static member's
  // initializer, which each specialization reads again with its arguments bound.
  bool replayed_initializer_ = false;
  bool in_template_id_lookahead_ = false;
  bool alias_constraints_enabled_ = true;
  bool record_nested_constraint_groups_ = false;
  u32 alias_constraint_failures_ = 0;
  int angle_ = 0;               // inside a template argument or parameter list, outside parentheses
  u32 deferred_argument_checks_ = 0;  // checks a dependent canonical argument may not retain
  u32 deferred_immediate_calls_ = 0;
  u32 deferred_class_immediate_calls_ = 0;
  u32 deferred_rank_checks_ = 0;
  u32 deferred_qualified_type_arguments_ = 0;  // dependent qualified types read as template arguments
  u32 deferred_alias_type_arguments_ = 0;
  struct TypeAliasCheckScope;
  TypeAliasCheckScope* type_alias_checks_ = nullptr;
  bool half_ = false;           // the current `>>` has had its first `>` taken by a template-id
public:
  // An initializer that each specialization reads again, apart from the replay of its variable
  // template-ids' arguments that `TemplateArgumentReplayScope` chooses.
  struct ReplayedInitializerScope {
    Parser& parser;
    bool saved;
    ReplayedInitializerScope(Parser& parser, bool replayed)
        : parser(parser), saved(std::exchange(parser.replayed_initializer_, replayed)) {}
    ~ReplayedInitializerScope() { parser.replayed_initializer_ = saved; }
  };
  // `nested` keeps whether the enclosing initializer is replayed: a template-id or type-id
  // within it is read again with that initializer.
  struct TemplateArgumentReplayScope {
    Parser& parser;
    TemplateArgumentReplay saved;
    bool saved_initializer;
    TemplateArgumentReplayScope(Parser& parser, TemplateArgumentReplay mode, bool nested = false)
        : parser(parser), saved(std::exchange(parser.template_argument_replay_, mode)),
          saved_initializer(std::exchange(parser.replayed_initializer_,
                                          nested ? parser.replayed_initializer_
                                                 : mode == TemplateArgumentReplay::variable_initializer ||
                                                       mode == TemplateArgumentReplay::static_initializer)) {}
    ~TemplateArgumentReplayScope() {
      parser.template_argument_replay_ = saved;
      parser.replayed_initializer_ = saved_initializer;
    }
  };
  bool body = false;  // the part is a function body, not a declaration part
  bool dependent_decay_copy_body = false;  // a function template's compound statement, before replay
  enum class ExpansionBody { none, pattern, instance };
  ExpansionBody expansion_body_ = ExpansionBody::none;
  bool substituting_partial_arguments = false;
  bool class_template_base = false;  // class instantiation substitutes or reparses this base type
  bool namespace_alias_type = false;  // the namespace alias instantiation reparses this type-id
  bool member_alias_type = false;  // the class instantiation reparses this type-id
  bool replayed_member_alias_type = false;  // a member alias replayed with its template arguments
  bool replayed_member_array_bound_ = false;  // a member array's bound, evaluated again in each specialization
private:
  EntityId constructor_handler_ = EntityId::none;
  struct TypeRequirementScope {
    Parser& parser;
    bool saved = std::exchange(parser.in_type_requirement_, true);
    ~TypeRequirementScope() { parser.in_type_requirement_ = saved; }
  };
  struct TypeAliasCheckScope {
    Parser& parser;
    TypeAliasChecks checks;
    TypeAliasCheckScope* saved = parser.type_alias_checks_;
    bool type_default;
    TypeAliasCheckScope(Parser& parser, bool collect_here, bool type_default)
        : parser(parser), type_default(type_default) {
      if (collect_here) parser.type_alias_checks_ = this;
    }
    ~TypeAliasCheckScope() { parser.type_alias_checks_ = saved; }
  };
  struct TemplateIdLookahead {
    Parser& parser;
    bool saved;
    TemplateIdLookahead(Parser& parser, bool lookahead)
        : parser(parser), saved(std::exchange(parser.in_template_id_lookahead_, lookahead)) {}
    ~TemplateIdLookahead() { parser.in_template_id_lookahead_ = saved; }
  };
  struct DisableAliasConstraints {
    bool& enabled;
    bool saved = std::exchange(enabled, false);
    ~DisableAliasConstraints() { enabled = saved; }
  };
  // In a delimited operand, a `>` is an operator again ([temp.names]/4).
  struct Unangle {
    int& angle;
    int saved = std::exchange(angle, 0);
    ~Unangle() { angle = saved; }
  };
  struct DisableDependentDecayCopy {
    bool& enabled;
    bool saved = std::exchange(enabled, false);
    ~DisableDependentDecayCopy() { enabled = saved; }
  };
  std::optional<u32> address_op_;  // the token of an explicit unary `&`
  std::optional<u32> lambda_result_operand_;  // first token of a deducing lambda's return operand
};

}  // namespace ycxx::parse
