// Linkage names (Itanium C++ ABI §5.1, "External Names"), as the object file spells them: Mach-O
// prefixes every C-level name with `_`.
//
// α subset (#39): entities of the global namespace whose types are fundamental types, pointers,
// cv-qualifiers and global-namespace classes (δ, #86). `main`, functions with C language linkage and variables are not mangled
// ([dcl.link], Itanium §5.1.2: a global-namespace variable's name is its identifier); other
// functions are `_Z <source-name> <bare-function-type>`, with substitutions for repeated
// qualified and pointer types (§5.1.10).
export module ycxx.pipeline:mangle;

import std;
import ycxx.ast;
import ycxx.hash;
import ycxx.lex;

export namespace ycxx::pipeline {

namespace ast = ycxx::ast;

// A function template specialization (§5.1.2, §5.1.5): its <template-args>, then its template's
// signature, return type first, with each template parameter as a <template-param> (§5.1.5.8).
// `pattern` is the template's function type; `args` the specialization's arguments.
struct TemplateSpec {
  ast::QualType pattern{};
  std::vector<ast::TemplateArg> args;
  // The template's parameters, for Clang's <template-param-decl> prefixes (`Tn`, `Tt`); none
  // leaves them out.
  std::vector<ast::TemplateParamSema> params{};
  // By argument: whether a template argument's head is equivalent to its parameter's, so that
  // Clang writes no `Tt` for it.
  std::vector<std::uint8_t> same_heads{};
  ast::WrittenConstraint head{}, trailing{};
  ast::SeqId<ast::TemplateParamSema> generic_invoker_head{};
  // The template's first parameter is an explicit object parameter ([dcl.fct]/6).
  bool explicit_object = false;
};
// The declaration data for a function's <encoding> nested inside another name.
struct LocalFunction {
  std::string name;
  ast::QualType type{};
  ast::EntityId scope = ast::EntityId::none;
  bool special = false;
  std::optional<TemplateSpec> spec;
  bool internal_name = false;
  bool c_name = false;
  // A non-template member's trailing requires-clause, which its <encoding> ends with (`Q`).
  ast::WrittenConstraint trailing{};
  bool explicit_object = false;  // a member function with an explicit object parameter
  std::string named_module{};
};

// The declaration named by a symbolic function template argument.
struct FunctionName {
  LocalFunction declaration;
  ast::LangLinkage lang = ast::LangLinkage::cxx;
};
using FunctionNames = std::function<std::optional<FunctionName>(ast::EntityId)>;

// An object named in a template argument or a pack index.
struct ObjectName {
  std::string name;
  ast::QualType type;
  ast::EntityId scope;
  bool internal;
  std::string named_module{};
};
using ObjectNames = std::function<std::optional<ObjectName>(ast::EntityId)>;

// Fails, naming the type, on what the α subset does not mangle yet.
// How a class, enumeration or namespace is named: its identifier ("(anonymous)" for an unnamed
// namespace), and the class or namespace it is in, or none for the global namespace.
struct ClassName {
  std::string name;
  ast::EntityId scope = ast::EntityId::none;
  // A class template specialization's template and arguments (§5.1.5.7).
  ast::EntityId templ = ast::EntityId::none;
  std::vector<ast::TemplateArg> args;
  bool is_class = false;  // a class, not a namespace: its member functions have `this`
  // A closure type (docs/design/closures.md): its function call operator's declared type, whose
  // parameters are its <lambda-sig>, its number among its context's closures of that signature,
  // and the function it is local to (`scope`), as a <local-name> (§5.1.6, §5.1.8).
  bool closure = false;
  ast::QualType closure_type{};
  std::vector<ast::TemplateParamSema> closure_head{};  // its explicit template parameters
  ast::WrittenConstraint closure_constraint{};
  ast::u16 closure_constraint_depth = 0;
  std::uint32_t closure_number = 0;
  std::shared_ptr<const LocalFunction> local{};
  std::optional<std::uint32_t> unnamed_type_ordinal{};
  ast::EntityId closure_variable = ast::EntityId::none;
  std::optional<ast::SeqId<ast::TemplateParamSema>> template_params{};
  // A local class ([class.local]): the function it is local to (`local`), and its number among
  // that function's local classes of its name (`closure_number`), or among its unnamed types
  // (`unnamed_type_ordinal`): a <local-name> with a discriminator (§5.1.6).
  bool local_class = false;
  std::optional<std::uint32_t> private_closure_number{};
  bool static_closure = false;
  // A TU-local closure in a class or namespace (`scope`), owned by no function or variable
  // (#1549): `$_N` (`private_closure_number`) in its scope's <nested-name>.
  bool closure_in_scope = false;
  std::string named_module{};
};
using ClassNames = std::function<ClassName(ast::EntityId)>;

// A standalone <type> encoding, with an initially empty substitution table (§5.1.5).
std::expected<std::string, std::string> mangled_type(const ast::Interners& in, ast::QualType type, const ClassNames& classes,
                                                     ast::Compatibility compatibility,
                                                     const ast::Target& target = ast::aarch64_darwin);

// The Itanium <special-name> for a class-valued template parameter object.
std::expected<std::string, std::string> mangled_template_parameter_object(const ast::Interners& in,
                                                                        const ast::TemplateArg& argument,
                                                                        const ClassNames& classes,
                                                                        ast::Compatibility compatibility,
                                                                        const ast::Target& target = ast::aarch64_darwin);

// `scope` is the class or namespace a function is a member of, none for the global namespace.
// Direct members of ::std use an <unscoped-name> with St (§5.1.5 and §5.1.10).
std::expected<std::string, std::string> mangled_function(const ast::Interners& in, std::string_view name,
                                                         ast::QualType type, const ClassNames& classes = {},
                                                         ast::EntityId scope = ast::EntityId::none,
                                                         bool special = false, const FunctionNames& functions = {},
                                                         const ObjectNames& objects = {},
                                                    ast::Compatibility compatibility = ast::Compatibility::spec,
                                                    const ast::Target& target = ast::aarch64_darwin,
                                                    const ast::WrittenConstraint& trailing = {},
                                                    bool explicit_object = false,
                                                         ast::EntityId inherited = ast::EntityId::none,
                                                         std::string_view named_module = {},
                                                         bool internal_name = false);

// `special`: `name` is a <ctor-dtor-name> (`C1`), a constructor template's specialization.
// `inherited`: the class whose constructor an inheriting constructor inherits; `name` is then
// `CI1` or `CI2`, which that class's type follows (§5.1.4.3).
std::expected<std::string, std::string> mangled_specialization(const ast::Interners& in, std::string_view name,
                                                               const TemplateSpec& spec, const ClassNames& classes = {},
                                                               ast::EntityId scope = ast::EntityId::none, bool special = false,
                                                               const FunctionNames& functions = {}, const ObjectNames& objects = {},
                                                    ast::Compatibility compatibility = ast::Compatibility::spec,
                                                    const ast::Target& target = ast::aarch64_darwin,
                                                    ast::EntityId inherited = ast::EntityId::none);

// <substitution> for the candidate at `index`: `S_`, then `S0_` … `SZ_`, `S10_` … (§5.1.10).
std::string substitution(std::size_t index);

std::string module_initializer_name(std::string_view name, std::string_view partition);

// The closure types named by a written constraint, in expression order.
void collect_constraint_lambdas(const ast::Interners& in, ast::ConstId expression, std::vector<ast::EntityId>& closures);

// The symbol of an entity: the mangled name or identifier with the platform prefix, if any.
std::expected<std::string, std::string> symbol_name(const ast::Interners& in, std::string_view name, ast::QualType type,
                                                    bool is_function, ast::LangLinkage lang,
                                                    const ClassNames& classes = {},
                                                    ast::EntityId scope = ast::EntityId::none,
                                                    bool special = false, const TemplateSpec* spec = nullptr,
                                                    bool leading_underscore = true, const FunctionNames& functions = {},
                                                    const ObjectNames& objects = {},
                                                    ast::Compatibility compatibility = ast::Compatibility::spec,
                                                    const ast::Target& target = ast::aarch64_darwin,
                                                    const ast::WrittenConstraint& trailing = {},
                                                    bool explicit_object = false,
                                                    ast::EntityId inherited = ast::EntityId::none,
                                                    std::string_view named_module = {}, bool internal_name = false);

}  // namespace ycxx::pipeline

namespace ycxx::pipeline {

namespace {

std::string module_name_encoding(std::string_view name) {
  std::string result;
  for (auto component : name | std::views::split('.')) {
    const std::string_view part(component);
    std::format_to(std::back_inserter(result), "W{}{}", part.size(), part);
  }
  return result;
}

}  // namespace

std::string module_initializer_name(std::string_view name, std::string_view partition) {
  std::string result = "_ZGI" + module_name_encoding(name);
  if (!partition.empty()) result += "WP" + module_name_encoding(partition).substr(1);
  return result;
}

void collect_constraint_lambdas(const ast::Interners& in, ast::ConstId expression, std::vector<ast::EntityId>& closures) {
  if (expression == ast::ConstId::none) return;
  ast::dispatch<ast::ValueKinds>(in.values.kind(expression), [&]<class T>(std::type_identity<T>) {
    const auto value = in.values.get<T>(expression);
    if constexpr (std::is_same_v<T, ast::VWrittenLambda>) {
      closures.push_back(value.closure);
    } else {
      auto visit = [&](this auto&& walk, const auto& object) -> void {
        ast::for_each_ref(object, [&]<class H>(const H& handle) {
          if constexpr (std::is_same_v<H, ast::ConstId>) {
            collect_constraint_lambdas(in, handle, closures);
          } else if constexpr (std::is_same_v<H, ast::SeqId<ast::ConstId>> ||
                               std::is_same_v<H, ast::SeqId<ast::TemplateArg>> ||
                               std::is_same_v<H, ast::SeqId<ast::WrittenRequirement>>) {
            for (const auto& element : in.seqs.elements(handle)) walk(element);
          }
        });
      };
      visit(value);
    }
  });
}

// Itanium §5.1.5.2, <builtin-type>.
std::optional<std::string_view> builtin_code(ast::Builtin b) { return ast::itanium_builtin_code(b); }

// <seq-id>: base 36 with digits and upper-case letters.
std::string substitution(std::size_t index) {
  if (index == 0) return "S_";
  std::size_t n = index - 1;
  std::string digits;
  do {
    std::size_t d = n % 36;
    digits.insert(digits.begin(), char(d < 10 ? '0' + d : 'A' + d - 10));
    n /= 36;
  } while (n);
  return "S" + digits + "_";
}

std::optional<std::string_view> operator_code(std::string_view op, std::size_t arity);

class Mangler {
 public:
  Mangler(const ast::Interners& in, const ClassNames& classes, const FunctionNames& functions, const ObjectNames& objects,
          ast::Compatibility compatibility, const ast::Target& target)
      : in_(in), classes_(classes), functions_(functions), objects_(objects), compatibility_(compatibility), target_(target) {}
  // The depth of the head of the template whose specialization is mangled: its parameters are
  // `T_`, `T0_`, …
  ast::u16 own_depth = 0;

  // <type> (§5.1.5), recording substitution candidates as they complete.
  std::expected<std::string, std::string> type(ast::QualType q) {
    q = in_.canonical(q);
    ast::Cv cv = ast::cv_of(q);
    ast::QualType bare = ast::without_cv(q);
    if (in_.types.is<ast::TDeferredAlias>(bare)) {
      const auto alias = in_.types.get<ast::TDeferredAlias>(bare);
      return type(const_cast<ast::Interners&>(in_).qualified(alias.result, cv));
    }
    std::string inner;
    if (auto b = ast::builtin_of(in_, bare)) {
      auto code = builtin_code(*b);
      if (!code) {
        // The front end's placeholder for a type it left dependent, an overload set or a bound
        // member function: a front-end gap that reaches the mangler, not a fundamental type
        // without a code (#1893). Callers append "is not supported yet".
        if (*b == ast::Builtin::dependent) return std::unexpected("a type the front end left dependent");
        if (*b == ast::Builtin::overload_set || *b == ast::Builtin::bound_member)
          return std::unexpected("the type of an unresolved overload set or bound member function");
        return std::unexpected("a parameter of an unsupported fundamental type");
      }
      inner = *code;
      if (cv == ast::Cv::none) return inner;  // builtin types are never substitution candidates
    }
    std::string qualifiers;  // <CV-qualifiers>: r V K
    if (std::to_underlying(cv) & 2) qualifiers += "V";
    if (std::to_underlying(cv) & 1) qualifiers += "K";
    if (inner.empty()) {
      if (in_.types.is<ast::TPointer>(in_.types.canon(bare))) {
        if (auto s = find(full_key(bare))) return qualify(qualifiers, *s, q);
        auto p = type(ast::pointee_of(in_, bare));
        if (!p) return p;
        inner = "P" + *p;
        candidates_.push_back(full_key(bare));
      } else if (in_.types.is<ast::TBitInt>(in_.types.canon(bare))) {
        if (auto s = find(full_key(bare))) return qualify(qualifiers, *s, q);
        auto bi = in_.types.get<ast::TBitInt>(in_.types.canon(bare));
        inner = std::format("{}{}_", bi.is_signed ? "DB" : "DU", bi.width);
        candidates_.push_back(full_key(bare));
      } else if (in_.types.is<ast::TComplex>(in_.types.canon(bare))) {
        if (auto s = find(full_key(bare))) return qualify(qualifiers, *s, q);
        auto e = type(in_.types.get<ast::TComplex>(in_.types.canon(bare)).elem);
        if (!e) return e;
        inner = "C" + *e;
        candidates_.push_back(full_key(bare));
      } else if (in_.types.is<ast::TMemberPtr>(in_.types.canon(bare))) {
        // <pointer-to-member-type> ::= M <class type> <member type> (Itanium §5.1.5.7, §5.1.8).
        // For a pointer-to-member-function, the member function type is never substituted from an
        // earlier entry, yet still occupies a substitution slot before the whole pointer-to-member.
        if (auto s = find(full_key(bare))) return qualify(qualifiers, *s, q);
        auto p = in_.types.get<ast::TMemberPtr>(in_.types.canon(bare));
        auto owner = type(p.cls);
        if (!owner) return owner;
        ast::QualType member_canon = in_.canonical(p.member);
        ast::QualType member_bare = ast::without_cv(member_canon);
        std::string member_encoded;
        if (in_.types.is<ast::TFunction>(in_.types.canon(member_bare))) {
          auto f = in_.types.get<ast::TFunction>(in_.types.canon(member_bare));
          auto sig = signature(f, true);
          if (!sig) return sig;
          if (std::to_underlying(f.cv) & 2) member_encoded += "V";
          if (std::to_underlying(f.cv) & 1) member_encoded += "K";
          if (f.noexcept_ != ast::ConstId::none && in_.values.is<ast::VInt>(f.noexcept_) &&
              in_.values.get<ast::VInt>(f.noexcept_).bits.lo != 0)
            member_encoded += "Do";
          member_encoded += f.linkage == ast::LangLinkage::c ? "FY" : "F";
          member_encoded += *sig;
          if (f.ref != ast::RefQual::none) member_encoded += f.ref == ast::RefQual::lvalue ? "R" : "O";
          member_encoded += "E";
          candidates_.push_back((std::uint64_t{0xff} << 32) | candidates_.size());
        } else {
          auto member = type(p.member);
          if (!member) return member;
          member_encoded = std::move(*member);
        }
        inner = "M" + *owner + member_encoded;
        candidates_.push_back(full_key(bare));
      } else if (in_.types.is<ast::TLRef>(in_.types.canon(bare)) || in_.types.is<ast::TRRef>(in_.types.canon(bare))) {
        // <type> ::= R <type> | O <type>, a substitution candidate (§5.1.5.4).
        if (auto s = find(full_key(bare))) return *s;
        ast::QualType c = in_.types.canon(bare);
        bool rv = in_.types.is<ast::TRRef>(c);
        auto r = type(rv ? in_.types.get<ast::TRRef>(c).referee : in_.types.get<ast::TLRef>(c).referee);
        if (!r) return r;
        candidates_.push_back(full_key(bare));
        return (rv ? "O" : "R") + *r;
      } else if (in_.types.is<ast::TArray>(in_.types.canon(bare))) {
        // <array-type> ::= A <dimension number> _ <element type>, a substitution candidate
        // (§5.1.5.6).
        if (auto s = find(full_key(bare))) return qualify(qualifiers, *s, q);
        auto a = in_.types.get<ast::TArray>(in_.types.canon(bare));
        // The dimension is a number, or a template parameter's <template-param>, which is an
        // <expression> here and not a substitution candidate.
        std::string dim;
        if (a.bound != ast::ConstId::none && in_.values.is<ast::VInt>(a.bound)) {
          dim = std::format("{}", in_.values.get<ast::VInt>(a.bound).bits.lo);
        } else if (a.bound != ast::ConstId::none && in_.values.is<ast::VDepParam>(a.bound) &&
                   in_.values.get<ast::VDepParam>(a.bound).depth == 0) {
          auto i = in_.values.get<ast::VDepParam>(a.bound).index;
          dim = i == 0 ? "T_" : std::format("T{}_", i - 1);
        } else if (a.bound != ast::ConstId::none && in_.values.is_dependent(a.bound)) {
          // Any other value-dependent bound is its <expression> (§5.1.5.6, #1191).
          auto x = expression(a.bound);
          if (!x) return x;
          dim = *x;
        } else if (a.bound != ast::ConstId::none) {
          return std::unexpected("an array of unknown or dependent bound");
        }
        // An incomplete array omits the dimension. It still has the `A_` prefix (§5.1.5.6).
        auto e = type(a.elem);
        if (!e) return e;
        inner = std::format("A{}_{}", dim, *e);
        candidates_.push_back(full_key(bare));
      } else if (in_.types.is<ast::TAuto>(in_.types.canon(bare))) {
        // A placeholder, as a template's declared return type keeps it: the builtin types `Da`
        // (auto) and `Dc` (decltype(auto)), not substitution candidates (§5.1.5.2).
        const auto placeholder = in_.types.get<ast::TAuto>(in_.types.canon(bare));
        inner = placeholder.decltype_auto ? "Dc" : "Da";
        if (placeholder.concept_ != ast::EntityId::none && compatibility_ == ast::Compatibility::clang) {
          // Clang encodes a constrained placeholder's concept and written arguments as `Dk`.
          auto concept_ = prefix(placeholder.concept_);
          if (!concept_) return concept_;
          if (in_.seqs.size(placeholder.args)) {
            auto args = template_args(in_.seqs.elements(placeholder.args));
            if (!args) return args;
            *concept_ += *args;
          }
          inner = "Dk" + delimit_name(*concept_, classes_(placeholder.concept_).scope);
        }
      } else if (in_.types.is<ast::TDepName>(in_.types.canon(bare))) {
        // `typename Q::n`: <nested-name> N <prefix> <source-name> E, a substitution candidate
        // (§5.1.5.3).
        if (auto s = find(full_key(bare))) return qualify(qualifiers, *s, q);
        const auto d = in_.types.get<ast::TDepName>(bare);
        if (compatibility_ == ast::Compatibility::clang && ast::DepNameForm(d.form) == ast::DepNameForm::template_name) {
          auto p = type(d.qualifier);
          if (!p) return p;
          inner = "sr" + *p + "E" + source_name(in_.names.spelling(d.name));
          candidates_.push_back(full_key(bare));
        } else {
          auto p = dep_prefix(bare);
          if (!p) return p;
          inner = "N" + *p + "E";
        }
      } else if (in_.types.is<ast::TTransform>(in_.types.canon(bare))) {
        // A type-trait built-in of a dependent type: a vendor-extended type `u <source-name>` with
        // its argument, `u11__remove_cvIT_E`, as Clang spells it (docs/EXTENSIONS.md).
        if (auto s = find(full_key(bare))) return qualify(qualifiers, *s, q);
        auto x = in_.types.get<ast::TTransform>(in_.types.canon(bare));
        const std::string_view n = lex::type_trait_info(lex::TypeTrait(x.trait)).name;
        if (compatibility_ == ast::Compatibility::gcc)
          return std::unexpected(std::format("a {}built-in type trait '{}' in the signature",
                                             dependent(x.arg) ? "dependent " : "", n));
        auto a = type(x.arg);
        if (!a) return a;
        inner = std::format("u{}{}I{}E", n.size(), n, *a);
        candidates_.push_back(full_key(bare));
      } else if (in_.types.is<ast::TDepSpec>(in_.types.canon(bare))) {
        // `TT<args>`: <template-template-param> <template-args>, the parameter a candidate, then
        // the whole (§5.1.5.8, §5.1.10).
        if (auto s = find(full_key(bare))) return qualify(qualifiers, *s, q);
        auto d = in_.types.get<ast::TDepSpec>(in_.types.canon(bare));
        // The parameter's own type, which sema interned when the template was declared.
        auto p = type(const_cast<ast::Interners&>(in_).intern_type(ast::TTemplateParam{d.depth, d.index, d.pack}));
        if (!p) return p;
        auto a = template_args(in_.seqs.elements(d.args));
        if (!a) return a;
        inner = *p + *a;
        candidates_.push_back(full_key(bare));
      } else if (in_.types.is<ast::TBuiltinSpec>(in_.types.canon(bare))) {
        // `__make_integer_seq<args>` while dependent: as Clang, a global class template of that
        // name, the name and the whole candidates (docs/EXTENSIONS.md).
        if (auto s = find(full_key(bare))) return qualify(qualifiers, *s, q);
        auto d = in_.types.get<ast::TBuiltinSpec>(in_.types.canon(bare));
        constexpr std::uint64_t name_key = (std::uint64_t{3} << 32) | 0;
        std::string n;
        if (auto s = find(name_key)) {
          n = *s;
        } else {
          n = source_name("__make_integer_seq");
          candidates_.push_back(name_key);
        }
        auto a = template_args(in_.seqs.elements(d.args));
        if (!a) return a;
        inner = n + *a;
        candidates_.push_back(full_key(bare));
      } else if (in_.types.is<ast::TPackIndex>(in_.types.canon(bare))) {
        // `T...[I]`: `Dy <type> <expression>`, a substitution candidate (§5.1.5); a pack bound to
        // its elements is the argument pack `J <template-arg>* E`, as GCC writes it. A constant
        // index is a literal of its own type: std::size_t when written, a parameter's type when
        // substituted (`Lm0E`, `Li1E`; DECISIONS §1.7).
        if (auto s = find(full_key(bare))) return qualify(qualifiers, *s, q);
        auto x = in_.types.get<ast::TPackIndex>(in_.types.canon(bare));
        std::string pack;
        if (x.bound && compatibility_ == ast::Compatibility::clang) {
          pack = "_SUBSTPACK_";
        } else if (x.bound) {
          pack = "J";
          for (const ast::TemplateArg& e : in_.seqs.elements(x.elems)) {
            auto m = template_arg(e);
            if (!m) return m;
            pack += *m;
          }
          pack += "E";
        } else {
          auto p = type(x.pack);
          if (!p) return p;
          pack = *p;
        }
        std::string index;
        if (x.written != ast::ConstId::none) {
          auto written = expression(x.written);
          if (!written) return written;
          index = *written;
        } else if (in_.values.is<ast::VDepParam>(x.index) && in_.values.get<ast::VDepParam>(x.index).depth == own_depth) {
          auto i = in_.values.get<ast::VDepParam>(x.index).index;
          index = i == 0 ? "T_" : std::format("T{}_", i - 1);
        } else if (in_.values.is<ast::VInt>(x.index)) {
          auto b = ast::builtin_of(in_, in_.values.get<ast::VInt>(x.index).type);
          auto code = b ? builtin_code(*b) : std::nullopt;
          if (!code) return std::unexpected("a pack index of a type other than a fundamental integer");
          index = std::format("L{}{}E", *code, in_.values.get<ast::VInt>(x.index).bits.lo);
        } else if (in_.values.is_dependent(x.index) && !in_.values.is<ast::VDepParam>(x.index)) {
          // Any other value-dependent index, such as `J::value` or `idx<J>`, is its expression
          // (`srT_5value`, `3idxIT_E`), as Clang and GCC write it.
          auto e = expression(x.index);
          if (!e) return e;
          index = *e;
        } else {
          return std::unexpected("a pack index that is not a constant or a template parameter");
        }
        inner = "Dy" + pack + index;
        candidates_.push_back(full_key(bare));
      } else if (in_.types.is<ast::TDecltype>(in_.types.canon(bare))) {
        // `decltype(X)` of a placeholder parameter bound to an expression: `DT <expression> E`, a
        // substitution candidate (§5.1.5.8).
        if (auto s = find(full_key(bare))) return qualify(qualifiers, *s, q);
        const ast::ConstId value = in_.types.get<ast::TDecltype>(in_.types.canon(bare)).value;
        // A function template's trailing `decltype` as written (#1884): `Dt` for a member access,
        // `DT` otherwise, and the function's parameters as `fp`, as Clang and GCC both write it.
        const bool written = in_.values.is<ast::VWrittenOperator>(value) || in_.values.is<ast::VWrittenMember>(value) ||
                             in_.values.is<ast::VWrittenCallee>(value);
        const bool saved_written = std::exchange(written_decltype_, written);
        auto e = expression(value);
        written_decltype_ = saved_written;
        if (!e) return e;
        // Otherwise GCC writes the id-expression form `Dt` (DECISIONS §1.7).
        const bool id_form = written ? in_.values.is<ast::VWrittenMember>(value) : compatibility_ == ast::Compatibility::gcc;
        inner = (id_form ? "Dt" : "DT") + *e + "E";
        candidates_.push_back(full_key(bare));
      } else if (in_.types.is<ast::TPackExpansion>(in_.types.canon(bare))) {
        // A pack expansion `Dp <type>`, a substitution candidate (§5.1.5).
        if (auto s = find(full_key(bare))) return qualify(qualifiers, *s, q);
        auto e = type(in_.types.get<ast::TPackExpansion>(in_.types.canon(bare)).pattern);
        if (!e) return e;
        inner = "Dp" + *e;
        candidates_.push_back(full_key(bare));
      } else if (in_.types.is<ast::TTemplateParam>(in_.types.canon(bare))) {
        // <template-param> ::= T_ | T <parameter-2 non-negative number> _, a substitution
        // candidate (§5.1.5.8, §5.1.10). Function templates of namespace scope have one level.
        if (auto s = find(full_key(bare))) return qualify(qualifiers, *s, q);
        auto p = in_.types.get<ast::TTemplateParam>(in_.types.canon(bare));
        // A template template parameter's own parameter, in Clang's <template-param-decl>:
        // `TL <level-1> _ [<index-1>] _`.
        // Its depth relative to the mangled template's own head (a member template's is inside its
        // class's, whose parameters are substituted).
        if (p.depth < own_depth) return std::unexpected("a template parameter of an enclosing template-head");
        int level = p.depth - own_depth;
        if (level != 0) inner = p.index == 0 ? std::format("TL{}__", level - 1) : std::format("TL{}_{}_", level - 1, p.index - 1);
        else inner = p.index == 0 ? "T_" : std::format("T{}_", p.index - 1);
        candidates_.push_back(full_key(bare));
      } else if (in_.types.is<ast::TFunction>(in_.types.canon(bare))) {
        // Function type qualifiers and the exception specification are encoded
        // before F, and the ref-qualifier before E (Itanium §5.1.5.3).
        if (auto s = find(full_key(bare))) return qualify(qualifiers, *s, q);
        auto f = in_.types.get<ast::TFunction>(in_.types.canon(bare));
        auto sig = signature(f, true);
        if (!sig) return sig;
        if (std::to_underlying(f.cv) & 2) inner += "V";
        if (std::to_underlying(f.cv) & 1) inner += "K";
        if (in_.values.is<ast::VDepParam>(f.noexcept_)) {
          auto operand = expression(f.noexcept_);
          if (!operand) return operand;
          inner += "DO" + *operand + "E";
        } else if (f.noexcept_ != ast::ConstId::none && in_.values.is<ast::VInt>(f.noexcept_) &&
                   in_.values.get<ast::VInt>(f.noexcept_).bits.lo != 0) {
          inner += "Do";
        }
        inner += f.linkage == ast::LangLinkage::c ? "FY" : "F";
        inner += *sig;
        if (f.ref != ast::RefQual::none) inner += f.ref == ast::RefQual::lvalue ? "R" : "O";
        inner += "E";
        candidates_.push_back(full_key(bare));
      } else if (in_.types.is<ast::TClass>(in_.types.canon(bare)) || in_.types.is<ast::TEnum>(in_.types.canon(bare))) {
        // <class-enum-type> ::= <name>: a global-namespace class is its <source-name>, a
        // substitution candidate (§5.1.5.3, §5.1.10).
        auto n = class_name(bare);
        if (!n) return n;
        inner = *n;
      } else {
        return std::unexpected("a parameter type other than a fundamental, pointer or class type");
      }
    }
    return qualify(qualifiers, inner, q);
  }

  // A global-namespace class's <source-name>, or its substitution once it has been mangled.
  std::expected<std::string, std::string> class_name(ast::QualType cls) {
    ast::QualType c = in_.types.canon(cls);
    if (in_.types.is<ast::TEnum>(c)) return entity_name(in_.types.get<ast::TEnum>(c).entity, true);
    return entity_name(in_.types.get<ast::TClass>(c).entity, false);
  }
  // A class's or enumeration's <name> as a type: its <source-name>, or, inside a class or a
  // namespace, a <nested-name> whose prefixes are candidates first (§5.1.5.3, §5.1.10). Classes
  // and namespaces are keyed by entity.
  std::expected<std::string, std::string> entity_name(ast::EntityId e, bool enumeration) {
    std::uint64_t key = (std::uint64_t{1} << 32) | std::to_underlying(e);
    if (auto s = find(key)) return *s;
    ClassName n = classes_ ? classes_(e) : ClassName{};
    if (n.closure) {
      // In a local class: `Z <encoding> E N <prefix> E [<discriminator>]` (§5.1.6).
      if (auto root = n.closure_in_scope ? local_root(e) : std::nullopt) {
        auto l = local_encoding(*root->second.local);
        if (!l) return l;
        return prefix(e).transform([&](std::string p) { return "Z" + *l + "EN" + p + "E" + discriminator(root->second); });
      }
      if (n.closure_variable != ast::EntityId::none || (n.closure_in_scope && n.scope != ast::EntityId::none))
        return prefix(e).transform([](std::string p) { return "N" + p + "E"; });
      if (n.closure_in_scope) {  // in the global namespace: an <unscoped-name>
        auto component = closure_component(n);
        if (component) candidates_.push_back(key);
        return component;
      }
      // A closure type as a type: the <local-name> `Z <encoding> E <closure-type-name>` (§5.1.6).
      if (!n.local) return std::unexpected("a closure type whose function is unknown");
      auto l = local_encoding(*n.local);
      if (!l) return l;
      auto component = closure_component(n);
      if (!component) return component;
      std::string r = "Z" + *l + "E" + *component;
      candidates_.push_back(key);
      return r;
    }
    if (n.name.empty() && !n.unnamed_type_ordinal)
      return std::unexpected(enumeration ? "an unnamed enumeration in a mangled type" : "a class whose name is unknown");
    // A local class, or a class nested in one: `Z <encoding> E <entity name> [<discriminator>]`.
    if (auto root = local_root(e)) {
      auto l = local_encoding(*root->second.local);
      if (!l) return l;
      std::string r = class_component(n);
      if (e != root->first) {
        auto p = prefix(n.scope);
        if (!p) return p;
        r = "N" + *p + r + "E";
      }
      r = "Z" + *l + "E" + r + discriminator(root->second);
      candidates_.push_back(key);
      return r;
    }
    if (n.templ != ast::EntityId::none) {
      // The template's name and the specialization are candidates (§5.1.5.3, §5.1.10).
      auto r = specialization_prefix(e, n);
      if (!r) return r;
      return delimit_name(*r, n.scope);
    }
    std::string r = class_component(n);
    if (n.scope != ast::EntityId::none) {
      auto p = prefix(n.scope);
      if (!p) return p;
      r = delimit_name(*p + r, n.scope);
    }
    candidates_.push_back(key);
    return r;
  }
  // The <prefix> naming class or namespace `e` inside a <nested-name>: its enclosing prefix, then
  // its own name, each a candidate as it completes.
  std::expected<std::string, std::string> prefix(ast::EntityId e) {
    std::uint64_t key = (std::uint64_t{1} << 32) | std::to_underlying(e);
    if (auto s = find(key)) return *s;
    ClassName n = classes_ ? classes_(e) : ClassName{};
    // The predefined abbreviation for ::std never gets a numbered substitution (§5.1.10).
    if (is_global_std(n)) return "St";
    if (n.closure) {
      // <closure-type-name> ::= Ul <lambda-sig> E [<number>] _, its parameter types or `v`; the
      // n-th closure of one signature in its context is numbered n − 2 (§5.1.8). Its context is
      // the <local-name> before the nested-name it begins.
      std::string r;
      if (n.closure_in_scope && n.scope != ast::EntityId::none) {
        auto owner = prefix(n.scope);
        if (!owner) return owner;
        r = *owner;
      } else if (n.closure_variable != ast::EntityId::none) {
        auto owner = prefix(n.closure_variable);
        if (!owner) return owner;
        r = *owner;
        // <closure-prefix> ::= <name> M (§5.1.8). GCC omits M for a variable template.
        if (compatibility_ != ast::Compatibility::gcc || classes_(n.closure_variable).templ == ast::EntityId::none)
          r += "M";
      }
      auto component = closure_component(n);
      if (!component) return component;
      r += *component;
      candidates_.push_back(key);
      return r;
    }
    if (n.name.empty() && !n.unnamed_type_ordinal) return std::unexpected("a scope whose name is unknown");
    if (n.templ != ast::EntityId::none) return specialization_prefix(e, n);
    if (n.local_class) {  // the <local-name>'s function comes before the nested-name it begins
      std::string r = class_component(n);
      candidates_.push_back(key);
      return r;
    }
    std::string r;
    if (n.scope != ast::EntityId::none) {
      auto p = prefix(n.scope);
      if (!p) return p;
      r = *p;
    }
    r += module_name_encoding(n.named_module) + class_component(n);
    candidates_.push_back(key);
    return r;
  }
  // Global names and direct members of ::std are <unscoped-name>s (§5.1.5).
  // Whether a name in `scope` is a <nested-name>, not an <unscoped-name> (global or `St`).
  bool nested_name(ast::EntityId scope) const {
    return scope != ast::EntityId::none && !(classes_ && is_global_std(classes_(scope)));
  }
  std::string delimit_name(std::string components, ast::EntityId scope) const {
    if (!nested_name(scope)) return components;
    return "N" + components + "E";
  }
  // The <data name> part of an <encoding> (§5.1.2), sharing substitutions with its use.
  std::expected<std::string, std::string> object_encoding(std::string_view name, ast::EntityId scope, bool internal = false,
                                                         std::string_view named_module = {}) {
    std::string component = (internal ? "L" : "") + source_name(name);
    component = module_name_encoding(named_module) + component;
    if (scope == ast::EntityId::none) return component;
    auto p = prefix(scope);
    if (!p) return p;
    return delimit_name(*p + component, scope);
  }
  // The local class that is class `e` or encloses it, with its name, if there is one.
  std::optional<std::pair<ast::EntityId, ClassName>> local_root(ast::EntityId e) const {
    for (int depth = 0; e != ast::EntityId::none && classes_ && depth < 64; ++depth) {
      ClassName n = classes_(e);
      if (!n.is_class || (n.closure && !n.closure_in_scope)) return std::nullopt;
      if (n.local_class) {
        if (!n.local) return std::nullopt;
        return std::pair{e, std::move(n)};
      }
      e = n.scope;
    }
    return std::nullopt;
  }
  // <discriminator> ::= _ <digit> | __ <number> _: the n-th local class of one name in its function
  // is numbered n − 2 (§5.1.6). Unnamed types are numbered by their <unnamed-type-name>.
  static std::string discriminator(const ClassName& local) {
    if (local.unnamed_type_ordinal || local.closure_number == 0) return "";
    const std::uint32_t d = local.closure_number - 1;
    return d < 10 ? "_" + std::to_string(d) : "__" + std::to_string(d) + "_";
  }
  // <unnamed-type-name> ::= Ut [<number>] _ (Itanium ABI §5.1.5.5).
  static std::string class_component(const ClassName& n) {
    if (!n.unnamed_type_ordinal) return source_name(n.name);
    std::uint32_t ordinal = *n.unnamed_type_ordinal;
    return "Ut" + (ordinal ? std::to_string(ordinal - 1) : "") + "_";
  }
  // `q` with its template parameters `delta` template-heads deeper, for the forms a <lambda-sig>
  // commonly has (cv-qualified parameters, pointers, references, arrays, function types and pack
  // expansions of them); none for any other dependent form. `keep_return`: a function type's
  // return type stays as it is, as the closure type's, which is no part of the <lambda-sig>.
  std::optional<ast::QualType> deeper(ast::QualType q, ast::u16 delta, bool keep_return = false) {
    auto& in = const_cast<ast::Interners&>(in_);
    const ast::QualType cq = in_.canonical(q);
    const ast::Cv cv = ast::Cv(std::to_underlying(cq) & 3);
    const auto c = in_.types.canon(ast::without_cv(cq));
    auto known_value = [&](ast::ConstId v) { return v == ast::ConstId::none || in_.values.is<ast::VInt>(v); };
    if (in_.types.is<ast::TBuiltin>(c) || in_.types.is<ast::TClass>(c) || in_.types.is<ast::TEnum>(c) ||
        in_.types.is<ast::TBitInt>(c) || in_.types.is<ast::TComplex>(c))
      return cq;
    if (in_.types.is<ast::TTemplateParam>(c)) {
      auto p = in_.types.get<ast::TTemplateParam>(c);
      p.depth = ast::u16(p.depth + delta);
      return in.intern_type(p, cv);
    }
    if (in_.types.is<ast::TPointer>(c))
      return deeper(in_.types.get<ast::TPointer>(c).pointee, delta).transform([&](ast::QualType t) { return in.intern_type(ast::TPointer{t}, cv); });
    if (in_.types.is<ast::TLRef>(c))
      return deeper(in_.types.get<ast::TLRef>(c).referee, delta).transform([&](ast::QualType t) { return in.intern_type(ast::TLRef{t}, cv); });
    if (in_.types.is<ast::TRRef>(c))
      return deeper(in_.types.get<ast::TRRef>(c).referee, delta).transform([&](ast::QualType t) { return in.intern_type(ast::TRRef{t}, cv); });
    if (in_.types.is<ast::TPackExpansion>(c))
      return deeper(in_.types.get<ast::TPackExpansion>(c).pattern, delta).transform([&](ast::QualType t) {
        return in.intern_type(ast::TPackExpansion{t}, cv);
      });
    if (in_.types.is<ast::TArray>(c)) {
      const auto a = in_.types.get<ast::TArray>(c);
      if (!known_value(a.bound)) return std::nullopt;
      return deeper(a.elem, delta).transform([&](ast::QualType t) { return in.intern_type(ast::TArray{t, a.bound}, cv); });
    }
    if (in_.types.is<ast::TMemberPtr>(c)) {
      const auto m = in_.types.get<ast::TMemberPtr>(c);
      auto cls = deeper(m.cls, delta);
      auto member = deeper(m.member, delta);
      if (!cls || !member) return std::nullopt;
      return in.intern_type(ast::TMemberPtr{*cls, *member}, cv);
    }
    if (in_.types.is<ast::TFunction>(c)) {
      ast::TFunction f = in_.types.get<ast::TFunction>(c);
      if (!known_value(f.noexcept_)) return std::nullopt;
      if (!keep_return) {
        auto ret = deeper(f.ret, delta);
        if (!ret) return std::nullopt;
        f.ret = *ret;
      }
      std::vector<ast::QualType> params;
      for (ast::QualType p : in_.seqs.elements(f.params)) {
        auto moved = deeper(p, delta);
        if (!moved) return std::nullopt;
        params.push_back(*moved);
      }
      f.params = in.intern_seq(std::span<const ast::QualType>(params));
      return in.intern_type(f, cv);
    }
    return std::nullopt;
  }
  // <lambda-sig> ::= <template-param-decl>* <parameter type>+: a generic lambda's explicit
  // template parameters, then its parameters' types (§5.1.8; `Ty` as Clang has it).
  std::expected<std::string, std::string> closure_sig(const ClassName& n) {
    std::string out;
    const auto saved_depth = std::exchange(own_depth, n.closure_constraint_depth);
    for (const ast::TemplateParamSema& p : n.closure_head) {
      auto d = param_decl(p);
      if (!d) {
        own_depth = saved_depth;
        return d;
      }
      out += *d;
    }
    auto constraint = constraint_suffix(n.closure_constraint, true);
    own_depth = saved_depth;
    if (!constraint) return constraint;
    out += *constraint;
    // The closure type's signature has a generic lambda's parameters at depth 0 (sema's
    // `rebased`). Inside another template's encoding (a member template of a class template
    // specialization taking the closure), they are moved to that template's own depth, so they
    // are written relative to it and share substitutions with its parameters' equal spellings,
    // as Clang and GCC do (`DaS2_` for `T_`). A form `deeper` does not walk is written at depth 0.
    ast::QualType closure_type = n.closure_type;
    if (own_depth != 0) {
      if (auto moved = deeper(closure_type, own_depth, true)) closure_type = *moved;
      else own_depth = 0;
    }
    auto sig = signature(in_.types.get<ast::TFunction>(in_.types.canon(closure_type)), false);
    own_depth = saved_depth;
    if (!sig) return sig;
    return out + *sig;
  }
  std::expected<std::string, std::string> closure_component(const ClassName& n) {
    if (n.private_closure_number) return source_name("$_" + std::to_string(*n.private_closure_number));
    return closure_sig(n).transform([&](const std::string& signature) {
      return "Ul" + signature + "E" + (n.closure_number ? std::to_string(n.closure_number - 1) : "") + "_";
    });
  }
  // A function's <encoding> (§5.1.2), without `_Z`: its <name>, a <nested-name> in a class or
  // namespace, then its parameter types. A member of a closure type is in a <local-name>, the
  // closure's function's <encoding> first (§5.1.6).
  // `trailing`: a non-template member's trailing requires-clause, as Clang and GCC encode it after
  // the parameters.
  // `explicit_object`: a member function with an explicit object parameter, whose <nested-name>
  // has `H` where the qualifiers would be, and whose parameters include the object's (§5.1.5.3,
  // as Clang 23 and GCC 16 mangle it).
  std::expected<std::string, std::string> encoding(std::string_view name, ast::QualType type, ast::EntityId scope,
                                                  bool special, bool internal_name = false,
                                                  const ast::WrittenConstraint& trailing = {},
                                                  bool explicit_object = false,
                                                  std::string_view named_module = {}) {
    ast::QualType c = in_.types.canon(type);
    if (!in_.types.is<ast::TFunction>(c)) return std::unexpected("not a function type");
    auto f = in_.types.get<ast::TFunction>(c);
    // An <operator-name> (§5.1.5.1) or a <source-name>; `+`, `-`, `*` and `&` mangle by arity,
    // `this` counted for a member.
    ClassName sc = scope != ast::EntityId::none && classes_ ? classes_(scope) : ClassName{};
    if (sc.closure && name == "__invoke" && compatibility_ == ast::Compatibility::gcc) name = "_FUN";
    std::size_t arity = in_.seqs.size(f.params) + (sc.is_class && !explicit_object ? 1 : 0);
    bool conversion = name == lex::conversion_function_name;
    std::string unqualified = std::format("{}{}", name.size(), name);
    if (name.starts_with(lex::literal_operator_prefix)) {
      unqualified = "li" + source_name(name.substr(lex::literal_operator_prefix.size()));
    } else if (!conversion && name.starts_with("operator") && name.size() > 8) {
      auto code = operator_code(name.substr(8), arity);
      if (!code) return std::unexpected(std::format("the operator function '{}'", name));
      unqualified = *code;
    }
    if (internal_name) unqualified = "L" + unqualified;
    const std::string module_prefix = module_name_encoding(named_module);
    std::string out = module_prefix + unqualified;
    if (scope != ast::EntityId::none) {
      std::string local;
      std::string disc;  // a local class's discriminator, after the whole nested-name (§5.1.6)
      if (sc.closure && sc.closure_variable == ast::EntityId::none && !sc.closure_in_scope) {
        if (!sc.local) return std::unexpected("a closure type whose function is unknown");
        auto l = local_encoding(*sc.local);
        if (!l) return l;
        local = "Z" + *l + "E";
      } else if (auto root = local_root(scope)) {
        auto l = local_encoding(*root->second.local);
        if (!l) return l;
        local = "Z" + *l + "E";
        disc = discriminator(root->second);
      }
      // <nested-name> ::= N [<CV-qualifiers>] <prefix> <unqualified-name> E, the member function's
      // cv-qualifiers in the order r V K (§5.1.5.3).
      auto p = prefix(scope);
      if (!p) return p;
      if (conversion) {
        auto target = this->type(f.ret);
        if (!target) return target;
        unqualified = "cv" + *target;
      }
      const std::string cv = explicit_object ? "H" : member_qualifiers(f);
      // A <ctor-dtor-name> (`C1`, `D1`) stands as it is; other names are <source-name>s.
      if (special) {
        auto n = ctor_dtor_name(name);
        if (!n) return n;
        unqualified = *n;
      }
      out = local + delimit_name(cv + *p + module_prefix + unqualified, scope) + disc;
    }
    auto sig = signature(f, false);
    if (!sig) return sig;
    auto constraint = constraint_suffix(trailing, false);
    if (!constraint) return constraint;
    return out + *sig + *constraint;
  }
  // A function template specialization's <encoding>, without `_Z` (§5.1.2).
  // `special`: `name` is a <ctor-dtor-name> (`C1`), a constructor template's specialization.
  std::expected<std::string, std::string> specialization_encoding(std::string_view name, const TemplateSpec& spec, ast::EntityId scope,
                                                                  bool special = false, bool internal_name = false) {
    // Template parameters are mangled relative to the specialization's own head (a member
    // template's is inside its class's), for its encoding only.
    ast::u16 saved = own_depth;
    if (!spec.params.empty()) own_depth = spec.params[0].depth;
    auto r = specialization_encoding_at(name, spec, scope, special, internal_name);
    own_depth = saved;
    return r;
  }
  std::expected<std::string, std::string> specialization_encoding_at(std::string_view name, const TemplateSpec& spec, ast::EntityId scope,
                                                                     bool special, bool internal_name) {
    ast::QualType c = in_.types.canon(spec.pattern);
    // A generic lambda's function call operator, a member function template of a closure type:
    // `N [<CV-qualifiers>] <prefix> <unqualified-name> <template-args> E` and its signature, in a
    // <local-name> when the class is a closure type (§5.1.5.3, §5.1.6).
    ClassName sc = scope != ast::EntityId::none && classes_ ? classes_(scope) : ClassName{};
    if (sc.closure && in_.types.is<ast::TFunction>(c)) {
      auto f = in_.types.get<ast::TFunction>(c);
      const bool conversion = name == lex::conversion_function_name;
      const bool gcc_generated = compatibility_ == ast::Compatibility::gcc && in_.seqs.size(spec.generic_invoker_head) != 0;
      if (gcc_generated && !conversion) name = "_FUN";
      std::string local;
      if (sc.closure_variable == ast::EntityId::none && !sc.closure_in_scope) {  // else its <closure-prefix> or scope
        if (!sc.local) return std::unexpected("a closure type whose function is unknown");
        auto l = local_encoding(*sc.local);
        if (!l) return l;
        local = "Z" + *l + "E";
      }
      auto p = prefix(scope);
      if (!p) return p;
      auto trailing_constraint = [&] {
        const auto saved_depth = std::exchange(own_depth, sc.closure_constraint_depth);
        auto result = constraint_suffix(spec.trailing, false);
        own_depth = saved_depth;
        return result;
      };
      const bool gcc_deduced = gcc_generated && in_.types.is<ast::TAuto>(in_.types.canon(f.ret));
      if (conversion) {
        auto target = [&]() -> std::expected<std::string, std::string> {
          if (!gcc_deduced) return type(ast::pointer_to(const_cast<ast::Interners&>(in_), c));
          auto signature = signature_for_closure(f, sc, spec, scope, true);
          if (!signature) return signature;
          const bool nonthrowing = in_.values.is<ast::VInt>(f.noexcept_) &&
                                   in_.values.get<ast::VInt>(f.noexcept_).bits.lo != 0;
          return (nonthrowing ? "PDoF" : "PF") + *signature + "E";
        }();
        if (!target) return target;
        candidates_.push_back((std::uint64_t{2} << 32) | candidates_.size());
        auto args = specialization_args(spec);
        if (!args) return args;
        std::string result = local + "NK" + *p + "cv" + *target + *args + "Ev";
        if (compatibility_ != ast::Compatibility::clang) return result;
        auto trailing = trailing_constraint();
        if (!trailing) return trailing;
        return result + *trailing;
      }
      std::string unqualified = std::format("{}{}", name.size(), name);
      if (name.starts_with("operator") && name.size() > 8) {
        auto code = operator_code(name.substr(8), in_.seqs.size(f.params) + 1);
        if (!code) return std::unexpected(std::format("the operator function '{}'", name));
        unqualified = *code;
      }
      candidates_.push_back((std::uint64_t{2} << 32) | candidates_.size());  // the <template-prefix>
      auto args = specialization_args(spec, /*nested=*/true);
      if (!args) return args;
      auto sig = signature_for_closure(f, sc, spec, scope, gcc_deduced);
      if (!sig) return sig;
      auto trailing = trailing_constraint();
      if (!trailing) return trailing;
      *sig += *trailing;
      return local + "N" + member_qualifiers(f) + *p + unqualified + *args + "E" + *sig;
    }
    // A conversion function template's <unqualified-name> is `cv <type>`, its return type in terms
    // of its own parameters, and its <encoding> has no return type (§5.1.3, §5.1.5.1).
    const bool conversion = name == lex::conversion_function_name && in_.types.is<ast::TFunction>(c);
    // An operator function template's <operator-name> by arity, its object counted (§5.1.5.1).
    std::optional<std::size_t> arity;
    if (in_.types.is<ast::TFunction>(c))
      arity = in_.seqs.size(in_.types.get<ast::TFunction>(c).params) + (nested_name(scope) && !spec.explicit_object ? 1 : 0);
    auto n = conversion ? conversion_template_name(in_.types.get<ast::TFunction>(c), scope)
                        : template_name(name, scope, special, internal_name, arity);
    if (!n) return n;
    // GCC's primary nested-name encoding uses only the arguments at this position.
    // A trailing requires-clause is still part of the subsequent function signature.
    const bool nested = nested_name(scope);
    const bool plain_arguments = compatibility_ == ast::Compatibility::gcc && nested &&
                                 in_.types.is<ast::TFunction>(c);
    auto args = plain_arguments ? template_args(spec.args) : specialization_args(spec, nested, *n);
    if (!args) return args;
    // A variable template specialization: its name and arguments, no type (§5.1.2).
    if (!in_.types.is<ast::TFunction>(c)) return delimit_name(*n + *args, scope);
    // A constructor or conversion function has no return type here.
    auto sig = signature(in_.types.get<ast::TFunction>(c), !special && !conversion);
    if (!sig) return sig;
    auto trailing = constraint_suffix(spec.trailing, false);
    if (!trailing) return trailing;
    *sig += *trailing;
    // In a <nested-name>, a member function template's qualifiers follow the `N`.
    const std::string qualifiers = spec.explicit_object ? "H" : member_qualifiers(in_.types.get<ast::TFunction>(c));
    return delimit_name(qualifiers + *n + *args, scope) + *sig;
  }
  // A member function's <CV-qualifiers> then its <ref-qualifier> in a <nested-name>, in the order
  // V K, then R or O (§5.1.5.3).
  static std::string member_qualifiers(const ast::TFunction& f) {
    std::string out = std::string(std::to_underlying(f.cv) & 2 ? "V" : "") + (std::to_underlying(f.cv) & 1 ? "K" : "");
    if (f.ref != ast::RefQual::none) out += f.ref == ast::RefQual::lvalue ? "R" : "O";
    return out;
  }
  std::expected<std::string, std::string> signature_for_closure(const ast::TFunction& invoker, const ClassName& closure,
                                                               const TemplateSpec& spec, ast::EntityId scope,
                                                               bool gcc_deduced_invoker) {
    if (!gcc_deduced_invoker) return signature(invoker, true);
    // GCC uses the direct call for a static operator. For a non-static
    // operator, it forms the dependent result through a null closure pointer.
    auto& in = const_cast<ast::Interners&>(in_);
    std::string out = "DTcloncl";
    if (!closure.static_closure) {
      const auto member = in_.types.get<ast::TFunction>(in_.types.canon(closure.closure_type));
      auto object = ast::with_cv(in.intern_type(ast::TClass{scope}), member.cv);
      auto pointer = type(ast::pointer_to(in, object, ast::Cv::const_));
      if (!pointer) return pointer;
      out = "DTcldtdeL" + *pointer + "0EonclI";
      for (const auto& parameter : in_.seqs.elements(spec.generic_invoker_head)) {
        if (parameter.pack) out += 'J';
        if (parameter.kind == ast::TemplateArgKind::value) {
          auto value = in.intern_value(ast::VDepParam{parameter.depth, parameter.index});
          if (parameter.pack) value = in.intern_value(ast::VDepExpansion{value});
          auto a = template_arg({ast::TemplateArgKind::value, parameter.type, value});
          if (!a) return a;
          out += *a;
        } else {
          auto t = in.intern_type(ast::TTemplateParam{parameter.depth, parameter.index, parameter.pack});
          if (parameter.pack) t = in.intern_type(ast::TPackExpansion{t});
          auto a = type(t);
          if (!a) return a;
          out += *a;
        }
        if (parameter.pack) out += 'E';
      }
      out += 'E';
    }
    std::size_t index = 0;
    for (auto p : in_.seqs.elements(invoker.params)) {
      if (in_.types.is<ast::TPackExpansion>(in_.types.canon(p))) {
        out += "sp";
        p = in_.types.get<ast::TPackExpansion>(in_.types.canon(p)).pattern;
      }
      auto forwarded = type(ast::rvalue_ref_to(in, p));
      if (!forwarded) return forwarded;
      out += "sc" + *forwarded;
      out += index == 0 ? "fp_" : std::format("fp{}_", index - 1);
      ++index;
    }
    auto parameters = signature(invoker, false);
    if (!parameters) return parameters;
    return out + "EE" + *parameters;
  }
  std::expected<std::string, std::string> local_encoding(const LocalFunction& f) {
    if (f.c_name) return source_name(f.name);
    if (f.spec) return specialization_encoding(f.name, *f.spec, f.scope, f.special, f.internal_name);
    return encoding(f.name, f.type, f.scope, f.special, f.internal_name, f.trailing, f.explicit_object, f.named_module);
  }

  // <bare-function-type>: the return type when `with_return`, then the parameter types, `v` for
  // none (§5.1.5.3).
  std::expected<std::string, std::string> signature(const ast::TFunction& f, bool with_return) {
    std::string out;
    if (with_return) {
      auto r = type(f.ret);
      if (!r) return r;
      out += *r;
    }
    auto params = in_.seqs.elements(f.params);
    if (params.empty() && !f.variadic) out += "v";
    for (ast::QualType p : params) {
      auto s = type(p);
      if (!s) return s;
      out += *s;
    }
    if (f.variadic) out += "z";
    return out;
  }

  // <template-args> ::= I <template-arg>+ E (§5.1.5.7).
  std::expected<std::string, std::string> template_args(
      std::span<const ast::TemplateArg> args, std::optional<ast::SeqId<ast::TemplateParamSema>> class_params = {}) {
    std::string out = "I";
    if (class_params && in_.seqs.size(*class_params) != args.size()) class_params.reset();
    for (std::size_t i = 0; i < args.size(); ++i) {
      const auto& a = args[i];
      std::optional<ast::QualType> class_parameter_type;
      if (class_params) {
        const auto parameter = in_.seqs.at(*class_params, i);
        // Only a direct argument-to-parameter match can certify the declared type.
        if (parameter.pack || a.kind == ast::TemplateArgKind::pack) class_params.reset();
        else if (parameter.kind == ast::TemplateArgKind::value && a.kind == ast::TemplateArgKind::value)
          class_parameter_type = parameter.type;
      }
      auto m = template_arg(a, class_parameter_type);
      if (!m) return m;
      out += *m;
    }
    return out + "E";
  }
  // One <template-arg>: a type, an argument pack `J … E`, or a value (§5.1.5.7).
  std::expected<std::string, std::string> template_arg(
      const ast::TemplateArg& a, std::optional<ast::QualType> class_parameter_type = {}) {
    std::string out;
    {
      if (a.kind == ast::TemplateArgKind::pack) {
        out = "J";
        for (const ast::TemplateArg& e : in_.seqs.elements(a.elems)) {
          auto m = template_arg(e);
          if (!m) return m;
          out += *m;
        }
        return out + "E";
      }
      if (a.kind == ast::TemplateArgKind::type)
        return a.value != ast::ConstId::none ? expression(a.value) : type(a.type);
      // A template: its <name>, the name a candidate (§5.1.5.7); while dependent, its parameter.
      if (a.kind == ast::TemplateArgKind::template_) return a.templ != ast::EntityId::none ? template_entity_name(a.templ) : type(a.type);
      // A non-type pack expansion: `sp` and its pattern, an <expression> (§5.1.6).
      if (in_.values.is<ast::VDepExpansion>(a.value)) {
        ast::ConstId pat = in_.values.get<ast::VDepExpansion>(a.value).pattern;
        if (!in_.values.is<ast::VDepParam>(pat) || in_.values.get<ast::VDepParam>(pat).depth != own_depth)
          return std::unexpected("a pack expansion that is not of a template parameter");
        auto i = in_.values.get<ast::VDepParam>(pat).index;
        return i == 0 ? std::string("XspT_E") : std::format("XspT{}_E", i - 1);
      }
      // A template parameter as an argument: an <expression>, `X T_ E` (§5.1.5.7, §5.1.6).
      if (in_.values.is<ast::VDepParam>(a.value) && in_.values.get<ast::VDepParam>(a.value).depth == own_depth) {
        auto i = in_.values.get<ast::VDepParam>(a.value).index;
        return i == 0 ? std::string("XT_E") : std::format("XT{}_E", i - 1);
      }
      // Any other value-dependent argument: `X <expression> E` (§5.1.5.7, §5.1.6).
      if (in_.values.is<ast::VDepOp>(a.value) || in_.values.is<ast::VDepVariable>(a.value) ||
          in_.values.is<ast::VDepConcept>(a.value) || in_.values.is<ast::VDepCall>(a.value) ||
          in_.values.is<ast::VDepMember>(a.value) || in_.values.is<ast::VDepPackIndex>(a.value) ||
          in_.values.is<ast::VDepConditional>(a.value) || in_.values.is<ast::VDepSizeofPack>(a.value)) {
        const auto fold = std::exchange(gcc_fold_, a.value);
        auto e = expression(a.value);
        gcc_fold_ = fold;
        if (!e) return e;
        return "X" + *e + "E";
      }
      if (in_.values.is<ast::VAggregate>(a.value)) {
        const auto& aggregate = in_.values.get<ast::VAggregate>(a.value);
        auto t = type(aggregate.type);
        if (!t) return t;
        auto fields = in_.seqs.elements(aggregate.elems);
        for (ast::ConstId field : fields)
          if (!in_.values.is<ast::VInt>(field))
            return std::unexpected("a non-integral template argument field");
        // Itanium's typed braced-init-list omits trailing zero initializers. The
        // aggregate constant itself still contains every field, including those zeroes.
        std::size_t count = fields.size();
        while (count && in_.values.get<ast::VInt>(fields[count - 1]).bits == ast::Bits128{}) --count;
        out = "Xtl" + *t;
        for (std::size_t i = 0; i < count; ++i) {
          const auto& field = in_.values.get<ast::VInt>(fields[i]);
          auto value = template_arg({ast::TemplateArgKind::value, field.type, fields[i]});
          if (!value) return value;
          out += *value;
        }
        return out + "EE";
      }
      if (ast::is_pointer(in_, a.type) && ast::is_function(in_, ast::pointee_of(in_, a.type)))
        return function_pointer_argument(a);
      // A null object pointer: `L <pointer type> 0 E`, as a null function pointer is. A
      // `std::nullptr_t` argument is the `nullptr` literal, `LDnE`, which Clang writes `LDn0E`
      // (§5.1.5.7, §5.1.6; `clang-nullptr-template-argument` in docs/compatibility.toml).
      if (in_.values.is<ast::VNullptr>(a.value)) {
        if (ast::is_pointer(in_, a.type)) {
          auto t = type(a.type);
          if (!t) return t;
          return "L" + *t + "0E";
        }
        if (auto b = ast::builtin_of(in_, a.type); b && *b == ast::Builtin::nullptr_t)
          return compatibility_ == ast::Compatibility::clang ? "LDn0E" : "LDnE";
      }
      if (ast::is_pointer(in_, a.type) && in_.values.is<ast::VLvalue>(a.value))
        return object_pointer_argument(a, class_parameter_type && in_.same_type(a.type, *class_parameter_type));
      if (ast::is_reference(in_, a.type) && in_.values.is<ast::VLvalue>(a.value)) {
        const auto address = in_.values.get<ast::VLvalue>(a.value);
        if (address.offset || in_.seqs.size(address.path) || !in_.values.is<ast::VEntity>(address.base))
          return std::unexpected("a reference argument without a whole named object");
        return expression(address.base);
      }
      // A value of an enumeration type: `L <type> <value> E`, the type as any <type> is, the value
      // its integer, `n` before a negative one (§5.1.5.7).
      if (in_.types.is<ast::TEnum>(in_.types.canon(ast::without_cv(in_.canonical(a.type)))) && in_.values.is<ast::VInt>(a.value)) {
        auto t = type(a.type);
        if (!t) return t;
        ast::Bits128 v = in_.values.get<ast::VInt>(a.value).bits;
        bool neg = ast::is_negative(v);
        return std::format("L{}{}{}E", *t, neg ? "n" : "", ast::wide::decimal(neg ? ast::wide::neg(v) : v));
      }
      auto b = ast::builtin_of(in_, a.type);
      auto code = b ? builtin_code(*b) : std::nullopt;
      if (!code || !in_.values.is<ast::VInt>(a.value)) return std::unexpected("a template argument that is not a type or an integer");
      auto v = in_.values.get<ast::VInt>(a.value).bits;
      bool neg = ast::is_signed(target_, *b) && ast::is_negative(v);
      out += std::format("L{}{}{}E", *code, neg ? "n" : "", ast::wide::decimal(neg ? ast::wide::neg(v) : v));
    }
    return out;
  }

  std::optional<ast::u16> forwarded_pack_index(const ast::TemplateArg& a) {
    if (a.kind == ast::TemplateArgKind::value) {
      if (!in_.values.is<ast::VDepExpansion>(a.value)) return std::nullopt;
      const auto pattern = in_.values.get<ast::VDepExpansion>(a.value).pattern;
      if (!in_.values.is<ast::VDepParam>(pattern)) return std::nullopt;
      const auto p = in_.values.get<ast::VDepParam>(pattern);
      return p.depth == own_depth ? std::optional(p.index) : std::nullopt;
    }
    const auto type = in_.types.canon(a.type);
    if (!in_.types.is<ast::TPackExpansion>(type)) return std::nullopt;
    const auto pattern = in_.types.get<ast::TPackExpansion>(type).pattern;
    if (!in_.types.is<ast::TTemplateParam>(pattern)) return std::nullopt;
    const auto p = in_.types.get<ast::TTemplateParam>(pattern);
    return p.pack && p.depth == own_depth ? std::optional(p.index) : std::nullopt;
  }

  // The <expression> of a template argument or a written dependent type (§5.1.6), #773.
  std::expected<std::string, std::string> expression(ast::ConstId v) {
    if (in_.values.is<ast::VNullptr>(v)) return "LDnE";
    if (in_.values.is<ast::VFloat>(v)) return floating_literal(in_.values.get<ast::VFloat>(v));
    if (in_.values.is<ast::VString>(v)) {
      const auto literal = in_.values.get<ast::VString>(v);
      auto array_type = type(literal.type);
      if (!array_type) return array_type;
      if (compatibility_ != ast::Compatibility::gcc) return "L" + *array_type + 'E';
      const auto array = in_.types.get<ast::TArray>(in_.types.canon(ast::without_cv(in_.canonical(literal.type))));
      std::string encoded = "tl" + *array_type;
      const auto units = in_.seqs.elements(literal.units);
      std::size_t count = units.size();
      while (count && units[count - 1] == 0) --count;
      if (count) {
        auto element = type(array.elem);
        if (!element) return element;
        for (std::size_t i = 0; i < count; ++i) encoded += std::format("L{}{}E", *element, units[i]);
      }
      return encoded + 'E';
    }
    if (in_.values.is<ast::VEntity>(v)) {
      const auto entity = in_.values.get<ast::VEntity>(v).entity;
      const auto name = objects_ ? objects_(entity) : std::nullopt;
      if (!name) return std::unexpected("a value expression whose external name is unknown");
      auto encoded = object_encoding(name->name, name->scope, name->internal, name->named_module);
      if (!encoded) return encoded;
      return "L_Z" + *encoded + "E";
    }
    if (in_.values.is<ast::VWrittenFold>(v)) {
      const auto fold = in_.values.get<ast::VWrittenFold>(v);
      auto op = operator_code(lex::spelling(lex::Tk(fold.token)), 2);
      if (!op) return std::unexpected("an unsupported fold operator");
      auto first = expression(fold.first);
      if (!first) return first;
      const bool binary = fold.second != ast::ConstId::none;
      std::string result = fold.left ? (binary ? "fL" : "fl") : (binary ? "fR" : "fr");
      result += *op;
      result += *first;
      if (!binary) return result;
      auto second = expression(fold.second);
      if (!second) return second;
      return result + *second;
    }
    if (in_.values.is<ast::VWrittenLambda>(v)) {
      const auto closure = in_.values.get<ast::VWrittenLambda>(v).closure;
      ClassName named = classes_ ? classes_(closure) : ClassName{};
      if (!named.closure) return std::unexpected("an unnamed closure in a written constraint");
      std::string scope;
      if (named.scope != ast::EntityId::none) {
        auto qualifier = prefix(named.scope);
        if (!qualifier) return qualifier;
        scope = *qualifier;
      }
      auto name = closure_component(named);
      if (!name) return name;
      candidates_.push_back((std::uint64_t{1} << 32) | std::to_underlying(closure));
      return "L" + delimit_name(scope + *name, named.scope) + "E";
    }
    if (in_.values.is<ast::VWrittenThis>(v)) return "fpT";
    if (in_.values.is<ast::VWrittenDelete>(v)) {
      const auto deletion = in_.values.get<ast::VWrittenDelete>(v);
      auto operand = expression(deletion.operand);
      if (!operand) return operand;
      return std::string(deletion.global ? "gs" : "") + (deletion.array ? "da" : "dl") + *operand;
    }
    if (in_.values.is<ast::VWrittenNew>(v)) {
      const auto allocation = in_.values.get<ast::VWrittenNew>(v);
      const bool array = allocation.bound != ast::ConstId::none;
      std::string out = std::string(allocation.global ? "gs" : "") + (array ? "na" : "nw");
      for (const auto placement : in_.seqs.elements(allocation.placement)) {
        auto argument = expression(placement);
        if (!argument) return argument;
        out += *argument;
      }
      out += '_';
      auto allocated = allocation.allocated;
      if (array && compatibility_ != ast::Compatibility::clang)
        allocated = const_cast<ast::Interners&>(in_).intern_type(ast::TArray{allocated, allocation.bound});
      auto encoded_type = type(allocated);
      if (!encoded_type) return encoded_type;
      out += *encoded_type;
      if (allocation.init_kind) {
        out += allocation.init_kind == 1 ? "pi" : "il";
        for (const auto initializer : in_.seqs.elements(allocation.initializer)) {
          auto argument = expression(initializer);
          if (!argument) return argument;
          out += *argument;
        }
      }
      return out + 'E';
    }
    if (in_.values.is<ast::VWrittenTrait>(v)) {
      const auto trait = in_.values.get<ast::VWrittenTrait>(v);
      std::string encoded = "u" + source_name(in_.names.spelling(trait.name));
      for (const auto argument : in_.seqs.elements(trait.arguments)) {
        auto name = type(argument);
        if (!name) return name;
        encoded += *name;
      }
      return encoded + 'E';
    }
    if (in_.values.is<ast::VWrittenOperator>(v)) {
      const auto op = in_.values.get<ast::VWrittenOperator>(v);
      const auto operands = in_.seqs.elements(op.operands);
      const auto token = lex::Tk(op.token);
      if (compatibility_ == ast::Compatibility::gcc && token == lex::Tk::minus && operands.size() == 1 &&
          in_.values.is<ast::VFloat>(operands.front()))
        return floating_literal(in_.values.get<ast::VFloat>(operands.front()), true);
      if (!operands.empty() && in_.values.is<ast::VType>(operands.front())) {
        const auto target = in_.values.get<ast::VType>(operands.front());
        auto cast = type(ast::with_cv(target.type, ast::Cv(target.cv)));
        if (!cast) return cast;
        const bool braced = token == lex::Tk::l_brace;
        const bool multiple = token == lex::Tk::l_paren && operands.size() != 2;
        std::string_view code = "cv";
        if (braced) code = "tl";
        else if (token == lex::Tk::kw_static_cast) code = "sc";
        else if (token == lex::Tk::kw_dynamic_cast) code = "dc";
        else if (token == lex::Tk::kw_reinterpret_cast) code = "rc";
        std::string result(code);
        result += *cast;
        if (multiple) result += '_';
        for (ast::ConstId operand : std::span(operands).subspan(1)) {
          auto child = expression(operand);
          if (!child) return child;
          result += *child;
        }
        if (braced || multiple) result += 'E';
        return result;
      }
      std::optional<std::string_view> code;
      switch (token) {
      case lex::Tk::l_paren: code = "cl"; break;
      case lex::Tk::l_square: code = "ix"; break;
      case lex::Tk::periodstar: code = "ds"; break;
      case lex::Tk::question: code = "qu"; break;
      case lex::Tk::kw_sizeof: {
        const bool decltype_type = operands.size() == 1 && in_.values.is<ast::VWrittenOperator>(operands.front()) &&
            lex::Tk(in_.values.get<ast::VWrittenOperator>(operands.front()).token) == lex::Tk::kw_decltype;
        code = decltype_type ? "st" : "sz";
        break;
      }
      case lex::Tk::kw_alignof: code = "at"; break;
      case lex::Tk::kw_decltype: code = operands.size() == 1 ? "Dt" : "DT"; break;
      case lex::Tk::ellipsis: code = "sZ"; break;
      case lex::Tk::kw_noexcept: code = "nx"; break;
      case lex::Tk::kw_throw: code = operands.empty() ? "tr" : "tw"; break;
      case lex::Tk::plusplus: code = operands.size() == 1 ? "pp_" : "pp"; break;
      case lex::Tk::minusminus: code = operands.size() == 1 ? "mm_" : "mm"; break;
      default: code = operator_code(lex::spelling(token), operands.size()); break;
      }
      if (!code) return std::unexpected("an unsupported written operator");
      // A subscript with other than one index ([expr.sub]) has no published encoding. Clang
      // follows `ix` with every operand; GCC encodes the indices as a call of `operator[]`.
      const bool gcc_index_list = compatibility_ == ast::Compatibility::gcc && token == lex::Tk::l_square &&
                                  operands.size() != 2;
      std::string encoded(*code);
      for (std::size_t i = 0; i < operands.size(); ++i) {
        if (gcc_index_list && i == 1) encoded += "clonix";
        if (operands[i] == ast::ConstId::none) continue;
        auto child = expression(operands[i]);
        if (!child) return child;
        encoded += *child;
      }
      if (gcc_index_list && operands.size() == 1) encoded += "clonix";
      if (token == lex::Tk::l_paren || token == lex::Tk::kw_decltype || gcc_index_list) encoded += 'E';
      return encoded;
    }
    if (in_.values.is<ast::VWrittenMember>(v)) {
      const auto member = in_.values.get<ast::VWrittenMember>(v);
      auto object = expression(member.object);
      if (!object) return object;
      std::string result = (member.arrow ? "pt" : "dt") + *object + source_name(in_.names.spelling(member.name));
      if (!member.template_id) return result;
      auto args = template_args(in_.seqs.elements(member.arguments));
      if (!args) return args;
      return result + *args;
    }
    if (in_.values.is<ast::VWrittenCallee>(v)) {
      const auto callee = in_.values.get<ast::VWrittenCallee>(v);
      std::string result;
      if (callee.scope != ast::ConstId::none) return class_callee(callee);
      // Clang names a builtin function as a resolved one, `L_Z 16__builtin_strlen E`; GCC as
      // written.
      if (callee.builtin && compatibility_ != ast::Compatibility::gcc)
        return "L_Z" + source_name(in_.names.spelling(callee.name)) + "E";
      if (compatibility_ != ast::Compatibility::gcc) {
        if (callee.resolved != ast::EntityId::none && functions_) {
          if (const auto function = functions_(callee.resolved)) {
            if (function->lang == ast::LangLinkage::c) return "L" + source_name(function->declaration.name) + "E";
            auto name = local_encoding(function->declaration);
            if (!name) return name;
            return "L_Z" + *name + "E";
          }
        }
        if (callee.global) result = "gs";
        const auto qualifier = in_.seqs.elements(callee.qualifier);
        if (!qualifier.empty()) {
          result += "sr";
          for (ast::NameId name : qualifier) result += source_name(in_.names.spelling(name));
          result += 'E';
        }
      }
      result += source_name(in_.names.spelling(callee.name));
      if (!callee.template_id) return result;
      auto args = template_args(in_.seqs.elements(callee.arguments));
      if (!args) return args;
      return result + *args;
    }
    if (in_.values.is<ast::VDepMember>(v)) {
      const auto member = in_.values.get<ast::VDepMember>(v);
      const auto qualifier = in_.types.canon(member.qualifier);
      if (compatibility_ != ast::Compatibility::gcc && classes_ && in_.types.is<ast::TClass>(qualifier)) {
        const auto scope = classes_(in_.types.get<ast::TClass>(qualifier).entity);
        if (scope.templ != ast::EntityId::none) {
          auto args = template_args(scope.args);
          if (!args) return args;
          std::string prefix = "sr";
          if (scope.scope != ast::EntityId::none) {
            prefix = unresolved_qualifier(scope.scope, true, false);
            prefix.pop_back();
          }
          return prefix + source_name(scope.name) + *args + "E" + source_name(in_.names.spelling(member.name));
        }
      }
      auto scope = type(qualifier);
      if (!scope) return scope;
      return "sr" + *scope + source_name(in_.names.spelling(member.name));
    }
    if (in_.values.is<ast::VConstraint>(v)) {
      const auto c = in_.values.get<ast::VConstraint>(v);
      std::string r = c.op == 0 ? "aa" : "oo";
      for (ast::ConstId value : in_.seqs.elements(c.operands)) {
        auto operand = expression(value);
        if (!operand) return operand;
        r += *operand;
      }
      return r;
    }
    if (in_.values.is<ast::VConceptParameter>(v)) {
      const auto c = in_.values.get<ast::VConceptParameter>(v);
      auto args = template_args(in_.seqs.elements(c.arguments));
      if (!args) return args;
      return source_name(in_.names.spelling(c.name)) + *args;
    }
    if (in_.values.is<ast::VDepConcept>(v)) {
      const auto c = in_.values.get<ast::VDepConcept>(v);
      ClassName n = classes_ ? classes_(c.concept_) : ClassName{};
      if (n.name.empty()) return std::unexpected("a concept whose name is unknown");
      auto args = template_args(in_.seqs.elements(c.args));
      if (!args) return args;
      return unresolved_qualifier(n.scope, c.qualified, c.global) + source_name(n.name) + *args;
    }
    if (in_.values.is<ast::VRequiresExpression>(v))
      return requires_expression(in_.values.get<ast::VRequiresExpression>(v));
    if (in_.values.is<ast::VRequiresParameter>(v))
      return requires_parameter(in_.values.get<ast::VRequiresParameter>(v));
    if (in_.values.is<ast::VDepExpansion>(v)) {  // `sp <expression>` (§5.1.6)
      auto pattern = expression(in_.values.get<ast::VDepExpansion>(v).pattern);
      if (!pattern) return pattern;
      return "sp" + *pattern;
    }
    if (in_.values.is<ast::VDepFnParam>(v)) {
      const auto parameter = in_.values.get<ast::VDepFnParam>(v);
      const ast::u64 level =
          requires_depth_ + parameter.depth + (compatibility_ == ast::Compatibility::gcc && !written_decltype_);
      return parameter_encoding(level, parameter.index, ast::Cv(parameter.cv));
    }
    if (in_.values.is<ast::VDepSizeofPack>(v)) {
      const auto pack = in_.values.get<ast::VDepSizeofPack>(v);
      if (pack.elems.index == 0) {
        if (pack.depth != own_depth) return std::unexpected("the size of an enclosing template parameter pack");
        return pack.index == 0 ? std::string("sZT_") : std::format("sZT{}_", pack.index - 1);
      }
      const auto elems = in_.seqs.elements(pack.elems);
      // GCC preserves the direct pack-size expression when an alias forwards one pack.
      if (compatibility_ == ast::Compatibility::gcc && elems.size() == 1)
        if (auto index = forwarded_pack_index(elems.front()))
          return *index == 0 ? std::string("sZT_") : std::format("sZT{}_", *index - 1);
      std::string result = "sP";
      for (const auto& e : elems) {
        auto arg = template_arg(e);
        if (!arg) return arg;
        result += *arg;
      }
      return result + 'E';
    }
    if (in_.values.is<ast::VDepPackIndex>(v)) {
      // `P...[I]`: `sy <template-param> <expression>`. Clang keeps a literal index's own type;
      // GCC and spec mode convert it to std::size_t, as for `T...[I]` (DECISIONS §1.7).
      // A pack bound to its elements is `J <template-arg>* E`, as GCC writes it; Clang writes the
      // pack's parameter as it was declared.
      const auto pack = in_.values.get<ast::VDepPackIndex>(v);
      std::string parameter = pack.index == 0 ? std::string("T_") : std::format("T{}_", pack.index - 1);
      if (pack.bound && compatibility_ != ast::Compatibility::clang) {
        parameter = "J";
        for (const ast::TemplateArg& e : in_.seqs.elements(pack.elems)) {
          auto m = template_arg(e);
          if (!m) return m;
          parameter += *m;
        }
        parameter += "E";
      } else if (!pack.bound && pack.depth != own_depth) {
        return std::unexpected("an index into an enclosing template parameter pack");
      }
      std::string index;
      if (in_.values.is<ast::VInt>(pack.at) && compatibility_ != ast::Compatibility::clang) {
        index = std::format("Lm{}E", in_.values.get<ast::VInt>(pack.at).bits.lo);
      } else {
        auto e = expression(pack.at);
        if (!e) return e;
        index = *e;
      }
      return "sy" + parameter + index;
    }
    if (in_.values.is<ast::VInt>(v)) {
      const auto value = in_.values.get<ast::VInt>(v);
      return template_arg({ast::TemplateArgKind::value, value.type, v});
    }
    if (in_.values.is<ast::VDepParam>(v)) {
      const auto parameter = in_.values.get<ast::VDepParam>(v);
      if (parameter.depth != own_depth) return std::unexpected("an enclosing value parameter");
      return parameter.index == 0 ? std::string("T_") : std::format("T{}_", parameter.index - 1);
    }
    if (in_.values.is<ast::VDepCall>(v)) {
      const auto& call = in_.values.get<ast::VDepCall>(v);
      if (in_.types.is<ast::TClass>(call.result_type))
        return std::unexpected("a class-valued dependent call in a template argument");
      const auto operands = in_.seqs.elements(call.args);
      if (operands.empty() || operands.front().kind == ast::TemplateArgKind::type) {
        const auto name = classes_ ? classes_(call.callee) : ClassName{};
        if (name.name.empty()) return std::unexpected("a dependent call whose function name is unknown");
        auto args = template_args(operands);
        if (!args) return args;
        return "cl" + source_name(name.name) + *args + "E";
      }
      const auto target = functions_ ? functions_(call.callee) : std::nullopt;
      if (!target) return std::unexpected("a dependent call whose function name is unknown");
      auto callee = local_encoding(target->declaration);
      if (!callee) return callee;
      std::string result = "clL_Z" + *callee + "E";
      for (const auto& operand : operands) {
        if (in_.values.is<ast::VDepParam>(operand.value)) {
          const auto& parameter = in_.values.get<ast::VDepParam>(operand.value);
          if (parameter.depth != own_depth) return std::unexpected("a dependent call with an enclosing template parameter");
          result += parameter.index == 0 ? "T_" : std::format("T{}_", parameter.index - 1);
          continue;
        }
        auto value = template_arg(operand);
        if (!value) return value;
        result += *value;
      }
      return result + "E";
    }
    if (in_.values.is<ast::VDepConditional>(v)) {  // `qu <expression> <expression> <expression>` (#1781)
      if (compatibility_ == ast::Compatibility::gcc && v == gcc_fold_ && gcc_swaps_alternatives(v))
        return gcc_swapped_conditional(v);
      std::string encoded = "qu";
      for (const ast::TemplateArg& operand : in_.seqs.elements(in_.values.get<ast::VDepConditional>(v).operands)) {
        auto e = expression(operand.value);
        if (!e) return e;
        encoded += *e;
      }
      return encoded;
    }
    if (in_.values.is<ast::VDepVariable>(v)) {
      const ast::VDepVariable& d = in_.values.get<ast::VDepVariable>(v);
      ClassName n = classes_ ? classes_(d.templ) : ClassName{};
      if (n.name.empty()) return std::unexpected("a dependent variable template whose name is unknown");
      if (n.is_class) return std::unexpected("a dependent member variable template as a template argument");
      const bool gcc = compatibility_ == ast::Compatibility::gcc;
      auto args = template_args(in_.seqs.elements(gcc ? d.args : d.written_args));
      if (!args) return args;
      const auto written = in_.seqs.elements(d.qualifier);
      if (!gcc && !written.empty()) {
        std::string qualifier = d.global ? "gssr" : "sr";
        for (ast::NameId component : written) qualifier += source_name(in_.names.spelling(component));
        return qualifier + "E" + source_name(n.name) + *args;
      }
      return unresolved_qualifier(n.scope, d.qualified, d.global) + source_name(n.name) + *args;
    }
    if (in_.values.is<ast::VDepOp>(v)) {
      const ast::VDepOp& op = in_.values.get<ast::VDepOp>(v);
      auto operands = in_.seqs.elements(op.operands);
      if ((op.op == ast::DepOp::sizeof_type || op.op == ast::DepOp::alignof_type) && operands.size() == 1 &&
          operands.front().kind == ast::TemplateArgKind::type) {
        auto operand = type(operands.front().type);
        if (!operand) return operand;
        return (op.op == ast::DepOp::sizeof_type ? "st" : "at") + *operand;
      }
      // An operator: its <operator-name> and its operands' <expression>s (§5.1.6).
      if (ast::is_operator(op.op)) {
        std::string encoded(ast::operator_mangling(op.op));
        // `cv <type> <expression>`, `cv <type> _ <expression>* E`, `tl <type> <expression>* E` or
        // `sc <type> <expression>`.
        if (ast::is_type_conversion(op.op)) {
          if (operands.empty() || operands.front().kind != ast::TemplateArgKind::type)
            return std::unexpected("an explicit type conversion without its type");
          auto t = type(operands.front().type);
          if (!t) return t;
          encoded += *t;
          operands.erase(operands.begin());
          if (op.op == ast::DepOp::op_construct && operands.size() != 1) encoded += '_';
        }
        for (const ast::TemplateArg& operand : operands) {
          if (operand.kind != ast::TemplateArgKind::value) return std::unexpected("a type operand of an operator");
          auto e = expression(operand.value);
          if (!e) return e;
          encoded += *e;
        }
        if (op.op == ast::DepOp::op_call || op.op == ast::DepOp::op_construct_list ||
            (op.op == ast::DepOp::op_construct && operands.size() != 1))
          encoded += 'E';  // cl <expression>+ E
        return encoded;
      }
      if (op.op == ast::DepOp::logical_not && operands.size() == 1) {
        if (operands[0].kind != ast::TemplateArgKind::value) return std::unexpected("a type operand of '!'");
        auto e = expression(operands[0].value);
        if (!e) return e;
        return "nt" + *e;
      }
      // `a && b` over dependent variable-template-ids, kept as a conjunction (#3748): `aa`, as
      // the operator `&&` is written (§5.1.6).
      if (op.op == ast::DepOp::logical_and) {
        std::string encoded = "aa";
        for (const ast::TemplateArg& operand : operands) {
          if (operand.kind != ast::TemplateArgKind::value) return std::unexpected("a type operand of '&&'");
          auto e = expression(operand.value);
          if (!e) return e;
          encoded += *e;
        }
        return encoded;
      }
      return std::unexpected("a dependent type-trait operation as a template argument");
    }
    return std::unexpected("a dependent operation as a template argument");
  }

  // GCC writes some dependent conditionals with the condition inverted and the alternatives
  // swapped (docs/compatibility.toml `gcc-conditional-argument-inversion`, #209). As observed:
  // the conditional is a whole template argument, or the false alternative of one it swaps
  // (`gcc_fold_`); the true alternative names a variable, the false one is a compound
  // expression, the condition is a comparison, `!`, `&&` or `||`, and no operand names a
  // dependent member.
  ast::ConstId gcc_fold_ = ast::ConstId::none;
  std::optional<ast::VDepOp> operator_of(ast::ConstId v) const {
    if (!in_.values.is<ast::VDepOp>(v)) return std::nullopt;
    const ast::VDepOp op = in_.values.get<ast::VDepOp>(v);
    return ast::is_operator(op.op) ? std::optional(op) : std::nullopt;
  }
  bool layout_query(ast::ConstId v) const {
    if (!in_.values.is<ast::VDepOp>(v)) return false;
    const auto op = in_.values.get<ast::VDepOp>(v).op;
    return op == ast::DepOp::sizeof_type || op == ast::DepOp::alignof_type;
  }
  bool gcc_folds(ast::ConstId v) const {
    if (in_.values.is<ast::VInt>(v) || in_.values.is<ast::VFloat>(v) || in_.values.is<ast::VEntity>(v) ||
        in_.values.is<ast::VDepParam>(v) || layout_query(v))
      return true;
    const auto operands = [&](ast::SeqId<ast::TemplateArg> seq) {
      return std::ranges::all_of(in_.seqs.elements(seq), [&](const ast::TemplateArg& a) {
        return a.kind == ast::TemplateArgKind::value && gcc_folds(a.value);
      });
    };
    if (const auto op = operator_of(v)) return op->op < ast::DepOp::op_assign && operands(op->operands);
    if (in_.values.is<ast::VDepCall>(v)) return operands(in_.values.get<ast::VDepCall>(v).args);
    if (in_.values.is<ast::VDepConditional>(v)) return operands(in_.values.get<ast::VDepConditional>(v).operands);
    return false;
  }
  bool floating_operand(const ast::TemplateArg& a) const {
    const ast::QualType t = in_.types.canon(ast::without_cv(in_.canonical(a.type)));
    return in_.values.is<ast::VFloat>(a.value) ||
           (in_.types.is<ast::TBuiltin>(t) && ast::is_floating(in_.types.get<ast::TBuiltin>(t).b));
  }
  // The comparison that inverts `op`'s, or none. GCC inverts `<` and its kin only on
  // non-floating operands.
  std::optional<ast::DepOp> inverted_comparison(const ast::VDepOp& op) const {
    using D = ast::DepOp;
    const bool floating = std::ranges::any_of(in_.seqs.elements(op.operands),
                                              [&](const ast::TemplateArg& a) { return floating_operand(a); });
    switch (op.op) {
    case D::op_eq: return D::op_ne;
    case D::op_ne: return D::op_eq;
    case D::op_lt: return floating ? std::nullopt : std::optional(D::op_ge);
    case D::op_ge: return floating ? std::nullopt : std::optional(D::op_lt);
    case D::op_gt: return floating ? std::nullopt : std::optional(D::op_le);
    case D::op_le: return floating ? std::nullopt : std::optional(D::op_gt);
    default: return std::nullopt;
    }
  }
  bool gcc_inverts(ast::ConstId cond) const {
    const auto op = operator_of(cond);
    if (!op) return false;
    return op->op == ast::DepOp::op_not || op->op == ast::DepOp::op_and || op->op == ast::DepOp::op_or ||
           inverted_comparison(*op).has_value();
  }
  bool gcc_swaps_alternatives(ast::ConstId v) const {
    const auto operands = in_.seqs.elements(in_.values.get<ast::VDepConditional>(v).operands);
    if (operands.size() != 3 || !gcc_folds(v) || !in_.values.is<ast::VEntity>(operands[1].value)) return false;
    const ast::ConstId alternative = operands[2].value;
    const bool compound = operator_of(alternative).has_value() || layout_query(alternative) || in_.values.is<ast::VDepCall>(alternative) ||
                          (in_.values.is<ast::VDepConditional>(alternative) && gcc_swaps_alternatives(alternative));
    return compound && gcc_inverts(operands[0].value);
  }
  // `!c`'s <expression>: a comparison inverted, `!` dropped, De Morgan's laws for `&&` and `||`.
  std::expected<std::string, std::string> gcc_inverted(ast::ConstId cond, bool top) {
    const auto op = operator_of(cond);
    if (op && (op->op == ast::DepOp::op_and || op->op == ast::DepOp::op_or)) {
      std::string encoded = op->op == ast::DepOp::op_and ? "oo" : "aa";
      for (const ast::TemplateArg& operand : in_.seqs.elements(op->operands)) {
        auto e = gcc_inverted(operand.value, /*top=*/false);
        if (!e) return e;
        encoded += *e;
      }
      return encoded;
    }
    if (op && op->op == ast::DepOp::op_not) return expression(in_.seqs.at(op->operands, 0).value);
    if (auto inverse = op ? inverted_comparison(*op) : std::nullopt) {
      std::string encoded(ast::operator_mangling(*inverse));
      for (const ast::TemplateArg& operand : in_.seqs.elements(op->operands)) {
        auto e = expression(operand.value);
        if (!e) return e;
        encoded += *e;
      }
      return encoded;
    }
    if (top) return std::unexpected("a condition GCC does not invert");
    auto e = expression(cond);
    if (!e) return e;
    return "nt" + *e;
  }
  std::expected<std::string, std::string> gcc_swapped_conditional(ast::ConstId v) {
    const auto operands = in_.seqs.elements(in_.values.get<ast::VDepConditional>(v).operands);
    const auto fold = std::exchange(gcc_fold_, ast::ConstId::none);
    auto cond = gcc_inverted(operands[0].value, /*top=*/true);
    gcc_fold_ = operands[2].value;
    auto f = cond ? expression(operands[2].value) : cond;
    gcc_fold_ = ast::ConstId::none;
    auto t = f ? expression(operands[1].value) : f;
    gcc_fold_ = fold;
    if (!t) return t;
    return "qu" + *cond + *f + *t;
  }

  // A callee `S::f` that a class qualifies (§5.1.6): its one function, `L <encoding> E`; GCC
  // otherwise writes `sr <class type> <name>`, Clang each qualifier level, `sr <level>+ E <name>`.
  std::expected<std::string, std::string> class_callee(const ast::VWrittenCallee& callee) {
    if (callee.resolved != ast::EntityId::none && functions_)
      if (const auto function = functions_(callee.resolved)) {
        auto name = local_encoding(function->declaration);
        if (!name) return name;
        return "L_Z" + *name + "E";
      }
    const auto written = in_.values.get<ast::VType>(callee.scope);
    const auto cls = in_.types.canon(written.type);
    std::string result;
    if (compatibility_ == ast::Compatibility::gcc || !classes_ || !in_.types.is<ast::TClass>(cls)) {
      auto scope = type(cls);
      if (!scope) return scope;
      result = "sr" + *scope;
    } else {
      const auto scope = classes_(in_.types.get<ast::TClass>(cls).entity);
      result = unresolved_qualifier(scope.scope, true, callee.global);
      if (result.ends_with('E')) result.pop_back();
      else result += "sr";
      result += source_name(scope.name);
      if (scope.templ != ast::EntityId::none) {
        auto args = template_args(scope.args);
        if (!args) return args;
        result += *args;
      }
      result += 'E';
    }
    result += source_name(in_.names.spelling(callee.name));
    if (!callee.template_id) return result;
    auto args = template_args(in_.seqs.elements(callee.arguments));
    if (!args) return args;
    return result + *args;
  }
  std::string unresolved_qualifier(ast::EntityId scope, bool qualified, bool global) {
    if (!qualified || compatibility_ == ast::Compatibility::gcc) return {};
    std::string qualifier = global ? "gs" : "";
    if (scope == ast::EntityId::none) return qualifier;
    std::vector<std::string> scopes;
    for (; scope != ast::EntityId::none;) {
      ClassName ns = classes_(scope);
      scopes.push_back(source_name(ns.name));
      scope = ns.scope;
    }
    qualifier += "sr";
    for (const auto& name : scopes | std::views::reverse) qualifier += name;
    return qualifier + "E";
  }

  // Proposed in Itanium ABI issue #24: rq for an omitted list, rQ for an explicit list.
  std::expected<std::string, std::string> requires_expression(const ast::VRequiresExpression& clause) {
    const auto parameters = in_.seqs.elements(clause.parameters);
    const bool list = clause.parameter_list && (!parameters.empty() || compatibility_ != ast::Compatibility::gcc);
    std::string encoded = list ? "rQ" : "rq";
    if (list) {
      if (parameters.empty()) encoded += 'v';
      for (const auto& parameter : parameters) {
        auto p = type(parameter);
        if (!p) return p;
        encoded += *p;
      }
      encoded += '_';
    }
    struct RestoreDepth {
      ast::u32& depth;
      ast::u32 saved;
      ~RestoreDepth() { depth = saved; }
    } restore{requires_depth_, requires_depth_};
    if (list) ++requires_depth_;
    for (const auto& requirement : in_.seqs.elements(clause.requirements)) {
      if (requirement.kind == ast::RequirementKind::type) {
        const auto target = in_.values.get<ast::VType>(requirement.operand);
        auto t = type(ast::with_cv(target.type, ast::Cv(target.cv)));
        if (!t) return t;
        encoded += 'T' + *t;
        continue;
      }
      auto operand = expression(requirement.operand);
      if (!operand) return operand;
      encoded += (requirement.kind == ast::RequirementKind::nested ? 'Q' : 'X') + *operand;
      if (requirement.noexcept_) encoded += 'N';
      if (requirement.result_constraint != ast::ConstId::none) {
        auto result = requirement_constraint(in_.values.get<ast::VDepConcept>(requirement.result_constraint));
        if (!result) return result;
        encoded += 'R' + *result;
      }
    }
    return encoded + 'E';
  }

  std::expected<std::string, std::string> requirement_constraint(const ast::VDepConcept& constraint) {
    const auto name = classes_ ? classes_(constraint.concept_) : ClassName{};
    if (name.name.empty()) return std::unexpected("a result constraint whose concept name is unknown");
    auto encoded = object_encoding(name.name, name.scope);
    if (!encoded) return encoded;
    const auto arguments = in_.seqs.elements(constraint.args);
    if (arguments.empty()) return encoded;
    auto args = template_args(arguments);
    if (!args) return args;
    if (compatibility_ != ast::Compatibility::gcc && encoded->starts_with('N'))
      encoded->insert(encoded->size() - 1, *args);
    else
      *encoded += *args;
    return encoded;
  }

  std::expected<std::string, std::string> requires_parameter(const ast::VRequiresParameter& parameter) const {
    if (parameter.scope >= requires_depth_) return std::unexpected("a requires-expression parameter outside its scope");
    ast::u64 level = requires_depth_ - parameter.scope - 1;
    if (compatibility_ == ast::Compatibility::clang)
      level = requires_depth_ - !template_head_constraint_;
    else if (compatibility_ == ast::Compatibility::gcc)
      level = ast::u64{0} - parameter.scope;
    return parameter_encoding(level, parameter.index, compatibility_ == ast::Compatibility::gcc ? ast::Cv::none : parameter.cv);
  }

  std::string parameter_encoding(ast::u64 level, ast::u16 index, ast::Cv cv) const {
    std::string encoded = level == 0 ? "fp" : std::format("fL{}p", level - 1);
    if (std::to_underlying(cv) & 2) encoded += 'V';
    if (std::to_underlying(cv) & 1) encoded += 'K';
    if (index) encoded += std::to_string(index - 1);
    return encoded + '_';
  }

  struct UnmangleableBuiltin {
    ast::NameId name;
    bool type_trait;
  };

  std::optional<UnmangleableBuiltin> unmangleable_builtin(ast::ConstId value) {
    if (value == ast::ConstId::none) return std::nullopt;
    if (in_.values.is<ast::VWrittenBuiltin>(value))
      return UnmangleableBuiltin{in_.values.get<ast::VWrittenBuiltin>(value).name, false};
    if (compatibility_ == ast::Compatibility::gcc && in_.values.is<ast::VWrittenTrait>(value)) {
      const auto trait = in_.values.get<ast::VWrittenTrait>(value);
      if (trait.gcc_predicate) return UnmangleableBuiltin{trait.name, true};
    }
    return ast::dispatch<ast::ValueKinds>(in_.values.kind(value), [&]<class T>(std::type_identity<T>) {
      const auto written = in_.values.get<T>(value);
      std::optional<UnmangleableBuiltin> found;
      auto visit = [&](this auto&& walk, const auto& object) -> void {
        ast::for_each_ref(object, [&]<class H>(const H& handle) {
          if (found) return;
          if constexpr (std::is_same_v<H, ast::ConstId>) {
            found = unmangleable_builtin(handle);
          } else if constexpr (std::is_same_v<H, ast::SeqId<ast::ConstId>> ||
                               std::is_same_v<H, ast::SeqId<ast::TemplateArg>> ||
                               std::is_same_v<H, ast::SeqId<ast::WrittenRequirement>>) {
            for (const auto& element : in_.seqs.elements(handle)) walk(element);
          }
        });
      };
      visit(written);
      return found;
    });
  }

  std::expected<std::string, std::string> constraint_suffix(const ast::WrittenConstraint& clause, bool template_head) {
    if (clause.tokens == Fp128{}) return std::string{};
    if (clause.expression != ast::ConstId::none) {
      if (compatibility_ == ast::Compatibility::gcc && in_.values.is<ast::VDepParam>(clause.expression))
        return std::string{};  // GCC 16 uses the unadorned symbol for a bare boolean template parameter.
      if (compatibility_ != ast::Compatibility::spec) {
        if (auto builtin = unmangleable_builtin(clause.expression)) {
          if (builtin->type_trait && template_head && in_.values.is<ast::VWrittenTrait>(clause.expression))
            return std::string{};
          return std::unexpected(std::format("the built-in {} '{}' in a written constraint",
                                             builtin->type_trait ? "type trait" : "expression",
                                             in_.names.spelling(builtin->name)));
        }
      }
      const auto checkpoint = candidates_.size();
      const bool old_template_head = std::exchange(template_head_constraint_, template_head);
      const auto outside_requires_depth = std::exchange(requires_depth_, 0);
      auto expr = expression(clause.expression);
      template_head_constraint_ = old_template_head;
      requires_depth_ = outside_requires_depth;
      if (expr) return "Q" + *expr;
      candidates_.resize(checkpoint);
    }
    // Keep unsupported written expressions distinct from each other and from unconstrained
    // functions. Use a vendor encoding until the expression has an interoperable mangling.
    return "Qu" + source_name(std::format("__ycxx_constraint_{:016x}{:016x}", clause.tokens.hi, clause.tokens.lo)) + "E";
  }

  std::expected<std::string, std::string> function_pointer_argument(const ast::TemplateArg& arg) {
    if (in_.values.is<ast::VNullptr>(arg.value)) {
      auto pointer = type(arg.type);
      if (!pointer) return pointer;
      return "L" + *pointer + "0E";
    }
    if (!in_.values.is<ast::VLvalue>(arg.value)) return std::unexpected("a non-address function pointer argument");
    const auto address = in_.values.get<ast::VLvalue>(arg.value);
    if (address.offset || in_.seqs.size(address.path) || !in_.values.is<ast::VEntity>(address.base))
      return std::unexpected("a function pointer argument without a function entity");
    const auto entity = in_.values.get<ast::VEntity>(address.base).entity;
    const auto target = functions_ ? functions_(entity) : std::nullopt;
    if (!target) return std::unexpected("a function pointer argument without an external name");
    // [conv.fctptr]: Clang encodes a conversion to a potentially throwing pointer before the
    // address expression. Its type participates in the substitution table before the name.
    std::string expression = "X";
    if (compatibility_ != ast::Compatibility::gcc &&
        in_.canonical(ast::pointee_of(in_, arg.type)) != in_.canonical(target->declaration.type)) {
      auto pointer = type(arg.type);
      if (!pointer) return pointer;
      expression += "cv" + *pointer;
    }
    // Itanium §5.1.6.2: the address-of expression contains the entity literal. A nested
    // C++ encoding uses this mangler so the entity and its enclosing name share substitutions.
    auto name = target->lang == ast::LangLinkage::c ? source_name(target->declaration.name)
                                                  : local_encoding(target->declaration);
    if (!name) return name;
    return expression + "adL_Z" + *name + "EE";
  }

  bool object_pointer_type_matches(ast::QualType pointee, ast::QualType object, bool fixed_class_parameter) const {
    pointee = in_.canonical(pointee);
    object = in_.canonical(object);
    if (ast::without_cv(pointee) == ast::without_cv(object)) return true;
    // The bare entity literal is shared by both peers for fixed class parameters. In other
    // template contexts the argument's pointer type can distinguish specializations (#1073).
    if (!fixed_class_parameter) return false;

    // [conv.ptr]: erasing an object pointer to cv void preserves the address and can add cv.
    if (ast::is_void(in_, pointee)) {
      if (ast::is_reference(in_, object) || ast::is_function(in_, object)) return false;
      // The canonical array type represents its cv-qualifiers on the elements.
      while (in_.types.is<ast::TArray>(object))
        object = in_.types.get<ast::TArray>(object).elem;
      const auto object_cv = std::to_underlying(ast::cv_of(object));
      const auto pointee_cv = std::to_underlying(ast::cv_of(pointee));
      return (pointee_cv & object_cv) == object_cv;
    }

    // [basic.link]: the named object's first declaration can lack the bound seen by the argument.
    if (!in_.types.is<ast::TArray>(object) || !in_.types.is<ast::TArray>(pointee)) return false;
    const auto declared = in_.types.get<ast::TArray>(object);
    const auto addressed = in_.types.get<ast::TArray>(pointee);
    return declared.bound == ast::ConstId::none && in_.values.is<ast::VInt>(addressed.bound) &&
           declared.elem == addressed.elem;
  }

  std::expected<std::string, std::string> object_pointer_argument(const ast::TemplateArg& arg, bool fixed_class_parameter) {
    const auto address = in_.values.get<ast::VLvalue>(arg.value);
    if (address.offset || in_.seqs.size(address.path) || !in_.values.is<ast::VEntity>(address.base))
      return std::unexpected("an object pointer argument without a whole named object");
    const auto entity = in_.values.get<ast::VEntity>(address.base).entity;
    const auto target = objects_ ? objects_(entity) : std::nullopt;
    if (!target) return std::unexpected("an object pointer argument without a supported object name");
    if (!object_pointer_type_matches(ast::pointee_of(in_, arg.type), target->type, fixed_class_parameter))
      return std::unexpected("an object pointer argument with a different pointee type");
    // Itanium §5.1.6.2: the address-of an entity literal. The name's prefix participates in the
    // enclosing symbol's substitution table, and qualification conversions keep the same value.
    auto name = object_encoding(target->name, target->scope, target->internal, target->named_module);
    if (!name) return name;
    return "XadL_Z" + *name + "EE";
  }

  // A class or alias template as a template argument: its <source-name>, in a namespace or class a
  // <nested-name>; keyed as a specialization's template-name is (§5.1.5.7, §5.1.10).
  std::expected<std::string, std::string> template_entity_name(ast::EntityId t) {
    std::uint64_t key = (std::uint64_t{1} << 32) | std::to_underlying(t);
    if (auto s = find(key)) return *s;
    ClassName n = classes_ ? classes_(t) : ClassName{};
    if (n.name.empty()) return std::unexpected("a template whose name is unknown");
    std::string r;
    if (n.scope != ast::EntityId::none) {
      auto p = prefix(n.scope);
      if (!p) return p;
      r = delimit_name(*p + source_name(n.name), n.scope);
    } else {
      r = source_name(n.name);
    }
    candidates_.push_back(key);
    return r;
  }
  // Whether a type names a template parameter.
  bool dependent(ast::QualType q) {
    ast::QualType c = in_.types.canon(ast::without_cv(in_.canonical(q)));
    if (in_.types.is<ast::TDeferredAlias>(c)) return dependent(in_.types.get<ast::TDeferredAlias>(c).result);
    if (in_.types.is<ast::TTemplateParam>(c) || in_.types.is<ast::TDepName>(c) || in_.types.is<ast::TPackExpansion>(c) ||
        in_.types.is<ast::TTransform>(c) || in_.types.is<ast::TDepSpec>(c) || in_.types.is<ast::TBuiltinSpec>(c) ||
        in_.types.is<ast::TPackIndex>(c) || in_.types.is<ast::TDecltype>(c))
      return true;
    if (in_.types.is<ast::TPointer>(c)) return dependent(in_.types.get<ast::TPointer>(c).pointee);
    if (in_.types.is<ast::TMemberPtr>(c)) {
      auto p = in_.types.get<ast::TMemberPtr>(c);
      return dependent(p.cls) || dependent(p.member);
    }
    if (in_.types.is<ast::TLRef>(c)) return dependent(in_.types.get<ast::TLRef>(c).referee);
    if (in_.types.is<ast::TRRef>(c)) return dependent(in_.types.get<ast::TRRef>(c).referee);
    if (in_.types.is<ast::TArray>(c)) return dependent(in_.types.get<ast::TArray>(c).elem);
    return false;
  }
  // Clang's <template-param-decl> for parameter `p` (an extension beyond the published ABI):
  // `Ty`, `Tn <type>`, `Tt <decl>* E`, `Tp <decl>` for a pack.
  std::expected<std::string, std::string> param_decl(const ast::TemplateParamSema& p, std::string_view owner = {}) {
    std::string r = p.pack ? "Tp" : "";
    if (p.kind == ast::TemplateArgKind::type) {
      if (p.type_constraint == ast::ConstId::none) return r + "Ty";
      if (in_.values.is<ast::VConceptParameter>(p.type_constraint)) {
        const auto concept_ = in_.values.get<ast::VConceptParameter>(p.type_constraint);
        r += "TkN" + std::string(owner) + source_name(in_.names.spelling(concept_.name));
        if (in_.seqs.size(concept_.arguments)) {
          auto args = template_args(in_.seqs.elements(concept_.arguments));
          if (!args) return args;
          r += *args;
        }
        return r + 'E';
      }
      const auto c = in_.values.get<ast::VDepConcept>(p.type_constraint);
      const ClassName n = classes_ ? classes_(c.concept_) : ClassName{};
      if (n.name.empty()) return std::unexpected("a constrained template parameter whose concept is unknown");
      std::string name = source_name(n.name);
      if (n.scope != ast::EntityId::none) {
        auto scope = prefix(n.scope);
        if (!scope) return scope;
        name = *scope + name;
      }
      std::string args;
      if (in_.seqs.size(c.args) != 0) {
        auto a = template_args(in_.seqs.elements(c.args));
        if (!a) return a;
        args = *a;
      }
      if (compatibility_ == ast::Compatibility::gcc)
        return r + "Tk" + delimit_name(name, n.scope) + args;
      return r + "Tk" + delimit_name(name + args, n.scope);
    }
    if (p.kind == ast::TemplateArgKind::value) {
      if (ast::lvalue_placeholder(p.placeholder)) return r + (p.placeholder == ast::Placeholder::const_lvalue_auto ? "TnRKDa" : "TnRDa");
      if (p.placeholder != ast::Placeholder::none) return r + (p.placeholder == ast::Placeholder::decltype_auto ? "TnDc" : "TnDa");
      auto t = type(p.type);
      if (!t) return t;
      return r + "Tn" + *t;
    }
    r += "Tt";
    for (const ast::TemplateParamSema& q : in_.seqs.elements(p.params)) {
      auto d = param_decl(q, owner);
      if (!d) return d;
      r += *d;
    }
    if (p.type_constraint != ast::ConstId::none) {
      auto requirement = expression(p.type_constraint);
      if (!requirement) return requirement;
      r += "Q" + *requirement;
    }
    return r + "E";
  }
  // A function template specialization's own <template-args>, with Clang's prefixes: `Tn <type>`
  // before a value whose parameter's type is dependent, `Tt <decl>* E` before a template whose head
  // is not the parameter's ([temp.arg.template]). GCC writes its prefixes only after an
  // <unscoped-name>: a template in a namespace other than `std`, or a member, has none (`nested`).
  std::expected<std::string, std::string> own_template_args(std::span<const ast::TemplateArg> args,
                                                            std::span<const ast::TemplateParamSema> params,
                                                            const std::vector<std::uint8_t>& same_heads,
                                                            bool nested, std::string_view owner) {
    std::string out = "I";
    for (std::size_t i = 0; i < args.size(); ++i) {
      const ast::TemplateArg& a = args[i];
      if (i < params.size()) {
        // Clang's choices, as its output has them: a value whose parameter's type is dependent, or
        // an empty pack of values; a template whose head is not the parameter's (for a pack, its
        // first element's), or an empty pack of templates. Type parameters get none.
        const ast::TemplateParamSema& p = params[i];
        bool empty = p.pack && a.kind == ast::TemplateArgKind::pack && in_.seqs.size(a.elems) == 0;
        bool same = i < same_heads.size() && same_heads[i];
        const bool gcc = compatibility_ == ast::Compatibility::gcc;
        const bool placeholder = p.placeholder != ast::Placeholder::none;
        const bool value_prefix = placeholder ? !gcc || !empty : !gcc && (dependent(p.type) || empty);
        const bool concept_dependent_head = p.kind == ast::TemplateArgKind::template_ &&
            (p.type_constraint != ast::ConstId::none ||
             std::ranges::any_of(in_.seqs.elements(p.params), [&](const ast::TemplateParamSema& q) {
               return in_.values.is<ast::VConceptParameter>(q.type_constraint);
             }));
        const bool decl = p.kind == ast::TemplateArgKind::value    ? value_prefix
                          : p.kind == ast::TemplateArgKind::template_ ? !p.concept_template &&
                                                                        (concept_dependent_head ||
                                                                         (empty ? !gcc : !same || (gcc && placeholder_head(p))))
                                                                      : p.type_constraint != ast::ConstId::none;
        if (decl && !(gcc && nested)) {
          auto d = param_decl(p, owner);
          if (!d) return d;
          out += *d;
        }
      }
      auto m = template_arg(a);
      if (!m) return m;
      out += *m;
    }
    return out + "E";
  }

  // Whether a template template parameter's own head declares a placeholder parameter: GCC then
  // writes its `Tt` prefix even for an argument whose head is the same.
  bool placeholder_head(const ast::TemplateParamSema& p) const {
    return std::ranges::any_of(in_.seqs.elements(p.params),
                               [](const ast::TemplateParamSema& q) { return q.placeholder != ast::Placeholder::none; });
  }
  std::expected<std::string, std::string> specialization_args(const TemplateSpec& spec, bool nested = false,
                                                               std::string_view owner = {}) {
    auto args = spec.params.empty() ? template_args(spec.args)
                                    : own_template_args(spec.args, spec.params, spec.same_heads, nested, owner);
    if (!args || spec.head.tokens == Fp128{}) return args;
    auto head = constraint_suffix(spec.head, true);
    if (!head) return head;
    args->pop_back();
    *args += *head + "E";
    return args;
  }

  // A function template's name before its <template-args>: an <unscoped-template-name>, or in a
  // namespace a <template-prefix> after the namespace's <prefix>; a substitution candidate either
  // way (§5.1.5.3, §5.1.10).
  std::expected<std::string, std::string> template_name(std::string_view name, ast::EntityId scope,
                                                       bool special, bool internal_name,
                                                       std::optional<std::size_t> arity = std::nullopt) {
    std::string r;
    if (scope != ast::EntityId::none) {
      auto p = prefix(scope);
      if (!p) return p;
      r = *p;
    }
    if (internal_name) r += "L";
    if (special) {
      auto n = ctor_dtor_name(name);
      if (!n) return n;
      r += *n;
    } else if (name.starts_with(lex::literal_operator_prefix)) r += "li" + source_name(name.substr(lex::literal_operator_prefix.size()));
    else if (auto code = arity && name.starts_with("operator") && name.size() > 8 ? operator_code(name.substr(8), *arity)
                                                                                    : std::nullopt)
      r += *code;
    else r += source_name(name);
    // Clang makes an inheriting constructor template's <template-prefix> no candidate either.
    if (!special || inherited_ == ast::EntityId::none || compatibility_ != ast::Compatibility::clang)
      candidates_.push_back((std::uint64_t{2} << 32) | candidates_.size());
    return r;
  }

  // A conversion function template's <template-prefix>: its class's <prefix>, then `cv` and the
  // template's return type (a candidate, as `template_name`'s).
  std::expected<std::string, std::string> conversion_template_name(const ast::TFunction& f, ast::EntityId scope) {
    std::string r;
    if (scope != ast::EntityId::none) {
      auto p = prefix(scope);
      if (!p) return p;
      r = *p;
    }
    auto target = type(f.ret);
    if (!target) return target;
    r += "cv" + *target;
    candidates_.push_back((std::uint64_t{2} << 32) | candidates_.size());
    return r;
  }

  // A class template specialization `e` as a <prefix>: its scope's prefix, the template's name (a
  // candidate, keyed by the template), the <template-args>, and the whole (a candidate).
  std::expected<std::string, std::string> specialization_prefix(ast::EntityId e, const ClassName& n) {
    std::string r;
    std::uint64_t tkey = (std::uint64_t{1} << 32) | std::to_underlying(n.templ);
    if (auto s = find(tkey)) {
      r = *s;
    } else {
      if (n.scope != ast::EntityId::none) {
        auto p = prefix(n.scope);
        if (!p) return p;
        r = *p;
      }
      r += source_name(n.name);
      candidates_.push_back(tkey);
    }
    auto a = template_args(n.args, n.template_params);
    if (!a) return a;
    r += *a;
    candidates_.push_back((std::uint64_t{1} << 32) | std::to_underlying(e));
    return r;
  }

  // <source-name>; an unnamed namespace is `_GLOBAL__N_1`, unique to its translation unit
  // (§5.1.4.4).
  static std::string source_name(std::string_view n) {
    if (n == "(anonymous)") n = "_GLOBAL__N_1";
    return std::format("{}{}", n.size(), n);
  }

 private:

  static bool is_global_std(const ClassName& scope) {
    return !scope.is_class && scope.scope == ast::EntityId::none && scope.name == "std";
  }

  // A qualified type is a candidate of its own, after its unqualified part.
  std::string qualify(const std::string& qualifiers, const std::string& inner, ast::QualType q) {
    if (qualifiers.empty()) return inner;
    if (auto s = find(full_key(q))) return *s;
    candidates_.push_back(full_key(q));
    return qualifiers + inner;
  }
  // Keys: a type is its canonical handle, an entity (a class or namespace) and a template name
  // have bit 32 or 33 set.
  std::uint64_t full_key(ast::QualType q) const { return std::to_underlying(in_.canonical(q)); }
  // The <prefix> a dependent member name `Q::n` or `Q::template n<args>` stands for inside its
  // `N … E` (§5.1.5.3): Q's own prefix when Q is one too, not a nested `N … E`; then the name, and
  // the arguments after the <template-prefix> `Q::n`. Each prefix is a candidate, the template
  // prefix keyed apart from the template-name argument `Q::template n`, which is a <type>.
  std::expected<std::string, std::string> dep_prefix(ast::QualType q) {
    q = in_.canonical(q);
    if (ast::cv_of(q) != ast::Cv::none) return type(q);
    const ast::QualType bare = in_.types.canon(q);
    // A class qualifier already sits inside the dependent name's delimiters.
    if (in_.types.is<ast::TClass>(bare)) return prefix(in_.types.get<ast::TClass>(bare).entity);
    if (!in_.types.is<ast::TDepName>(bare)) return type(q);
    if (auto s = find(full_key(bare))) return *s;
    auto d = in_.types.get<ast::TDepName>(bare);
    std::string r;
    auto prefix_and_name = [&]() -> std::expected<std::string, std::string> {
      auto p = dep_prefix(d.qualifier);
      if (!p) return p;
      return *p + source_name(in_.names.spelling(d.name));
    };
    if (ast::DepNameForm(d.form) == ast::DepNameForm::template_id) {
      auto& ins = const_cast<ast::Interners&>(in_);
      const std::uint64_t key = (std::uint64_t{4} << 32) |
          full_key(ins.intern_type(ast::TDepName{d.qualifier, d.name, std::uint8_t(ast::DepNameForm::template_name), {}}));
      if (auto s = find(key)) {
        r = *s;
      } else {
        auto p = prefix_and_name();
        if (!p) return p;
        r = *p;
        candidates_.push_back(key);
      }
      auto a = template_args(in_.seqs.elements(d.args));
      if (!a) return a;
      r += *a;
    } else {
      auto p = prefix_and_name();
      if (!p) return p;
      r = *p;
    }
    candidates_.push_back(full_key(bare));
    return r;
  }
  std::optional<std::string> find(std::uint64_t key) const {
    for (std::size_t i = 0; i < candidates_.size(); ++i)
      if (candidates_[i] == key) return substitution(i);
    return std::nullopt;
  }

  std::expected<std::string, std::string> floating_literal(ast::VFloat value, bool negate = false) {
    const auto format = ast::float_format(in_, target_, value.type);
    if (format == ast::FloatFormat::none) return std::unexpected("a target without this floating-point format");
    const auto code = builtin_code(*ast::builtin_of(in_, value.type));
    if (!code) return std::unexpected("a literal with an unsupported floating-point type");
    const auto shape = ast::shape_of(format);
    const unsigned width = shape.precision + shape.exponent + (format == ast::FloatFormat::x87_extended);
    if (negate) {
      if (width <= 64) value.bits.lo ^= ast::u64{1} << (width - 1);
      else value.bits.hi ^= ast::u64{1} << (width - 65);
    }
    if (width <= 64) return std::format("L{}{:0{}x}E", *code, value.bits.lo, width / 4);
    return std::format("L{}{:0{}x}{:016x}E", *code, value.bits.hi, (width - 64) / 4, value.bits.lo);
  }

  const ast::Interners& in_;
  const ClassNames& classes_;
  const FunctionNames& functions_;
  const ObjectNames& objects_;
  ast::Compatibility compatibility_;
  const ast::Target& target_;
  ast::u32 requires_depth_ = 0;
  bool written_decltype_ = false;  // in a function template's written trailing `decltype` (#1884)
  bool template_head_constraint_ = false;
  std::vector<std::uint64_t> candidates_;  // in order of completion
 public:
  // The class whose constructor the inheriting constructor being named inherits (§5.1.4.3).
  ast::EntityId inherited_ = ast::EntityId::none;
 private:
  // A <ctor-dtor-name>: `C1` as it is, or `CI1 <base class type>` for an inheriting constructor.
  // GCC makes the type a substitution candidate, as the ABI's <type> is. Clang does not, though
  // it keeps the candidates within it (a template-name, a namespace); the type is the last one.
  std::expected<std::string, std::string> ctor_dtor_name(std::string_view name) {
    if (inherited_ == ast::EntityId::none) return std::string(name);
    const std::size_t before = candidates_.size();
    auto base = type(const_cast<ast::Interners&>(in_).intern_type(ast::TClass{inherited_}));
    if (!base) return base;
    if (compatibility_ == ast::Compatibility::clang && candidates_.size() > before) candidates_.pop_back();
    return std::string(name) + *base;
  }
};

// Itanium §5.1.5.1 <operator-name>: the code of `operator<op>` taking `arity` operands.
std::optional<std::string_view> operator_code(std::string_view op, std::size_t arity) {
  if (op == " new") return "nw";
  if (op == " new[]") return "na";
  if (op == " delete") return "dl";
  if (op == " delete[]") return "da";
  if (op == " co_await") return "aw";
  static constexpr std::pair<std::string_view, std::string_view> binary[] = {
      {"+", "pl"},  {"-", "mi"},   {"*", "ml"},   {"&", "an"},  {"/", "dv"},  {"%", "rm"},  {"|", "or"},
      {"^", "eo"},  {"=", "aS"},   {"+=", "pL"},  {"-=", "mI"}, {"*=", "mL"}, {"/=", "dV"}, {"%=", "rM"},
      {"&=", "aN"}, {"|=", "oR"},  {"^=", "eO"},  {"<<", "ls"}, {">>", "rs"}, {"<<=", "lS"}, {">>=", "rS"},
      {"==", "eq"}, {"!=", "ne"},  {"<", "lt"},   {">", "gt"},  {"<=", "le"}, {">=", "ge"}, {"<=>", "ss"},
      {"&&", "aa"}, {"||", "oo"},  {",", "cm"},   {"->*", "pm"}, {"->", "pt"}, {"()", "cl"}, {"[]", "ix"},
      {"!", "nt"},  {"~", "co"},   {"++", "pp"},  {"--", "mm"}};
  if (arity == 1) {
    if (op == "+") return "ps";
    if (op == "-") return "ng";
    if (op == "*") return "de";
    if (op == "&") return "ad";
  }
  for (auto [s, code] : binary)
    if (s == op) return code;
  return std::nullopt;
}

std::expected<std::string, std::string> mangled_type(const ast::Interners& in, ast::QualType type, const ClassNames& classes,
                                                     ast::Compatibility compatibility, const ast::Target& target) {
  return Mangler(in, classes, {}, {}, compatibility, target).type(type);
}

std::expected<std::string, std::string> mangled_template_parameter_object(const ast::Interners& in,
                                                                        const ast::TemplateArg& argument,
                                                                        const ClassNames& classes,
                                                                        ast::Compatibility compatibility,
                                                                        const ast::Target& target) {
  auto encoding = Mangler(in, classes, {}, {}, compatibility, target).template_arg(argument);
  if (!encoding) return encoding;
  return "_ZTA" + *encoding;
}

std::expected<std::string, std::string> mangled_function(const ast::Interners& in, std::string_view name,
                                                         ast::QualType type, const ClassNames& classes,
                                                         ast::EntityId scope, bool special, const FunctionNames& functions,
                                                         const ObjectNames& objects, ast::Compatibility compatibility,
                                                         const ast::Target& target, const ast::WrittenConstraint& trailing,
                                                         bool explicit_object, ast::EntityId inherited,
                                                         std::string_view named_module, bool internal_name) {
  Mangler m(in, classes, functions, objects, compatibility, target);
  m.inherited_ = inherited;
  auto e = m.encoding(name, type, scope, special, internal_name, trailing, explicit_object, named_module);
  if (!e) return e;
  return "_Z" + *e;
}

std::expected<std::string, std::string> mangled_specialization(const ast::Interners& in, std::string_view name,
                                                               const TemplateSpec& spec, const ClassNames& classes,
                                                               ast::EntityId scope, bool special, const FunctionNames& functions,
                                                               const ObjectNames& objects, ast::Compatibility compatibility,
                                                               const ast::Target& target, ast::EntityId inherited) {
  Mangler m(in, classes, functions, objects, compatibility, target);
  m.inherited_ = inherited;
  auto e = m.specialization_encoding(name, spec, scope, special);
  if (!e) return e;
  return "_Z" + *e;
}

std::expected<std::string, std::string> symbol_name(const ast::Interners& in, std::string_view name, ast::QualType type,
                                                    bool is_function, ast::LangLinkage lang,
                                                    const ClassNames& classes, ast::EntityId scope,
                                                    bool special, const TemplateSpec* spec, bool leading_underscore,
                                                    const FunctionNames& functions, const ObjectNames& objects,
                                                    ast::Compatibility compatibility, const ast::Target& target,
                                                    const ast::WrittenConstraint& trailing, bool explicit_object,
                                                    ast::EntityId inherited, std::string_view named_module, bool internal_name) {
  const std::string prefix = leading_underscore ? "_" : "";
  if (spec) {
    auto m = mangled_specialization(in, name, *spec, classes, scope, special, functions, objects, compatibility, target,
                                    inherited);
    if (!m) return m;
    return prefix + *m;
  }
  if ((scope != ast::EntityId::none || !named_module.empty()) && !is_function) {
    // A static data member or a namespace's variable (§5.1.2).
    Mangler m(in, classes, functions, objects, compatibility, target);
    auto encoding = m.object_encoding(name, scope, false, named_module);
    if (!encoding) return encoding;
    return prefix + "_Z" + *encoding;
  }
  // [basic.start.main]: only the global namespace's `main` is the program's.
  // On WebAssembly, `int main(int, char**)` emits `__main_argc_argv`, while `int main()`
  // emits `__original_main` (with `__main_void` alias and 2-arg `main` thunk in Wasm assembly).
  if (is_function && name == "main" && scope == ast::EntityId::none) {
    if (target.is_wasm()) {
      const ast::QualType c = in.types.canon(type);
      if (in.types.is<ast::TFunction>(c) && in.seqs.size(in.types.get<ast::TFunction>(c).params) > 0)
        return prefix + "__main_argc_argv";
      return prefix + "__original_main";
    }
    return prefix + "main";
  }
  if (!is_function || lang == ast::LangLinkage::c)
    return prefix + std::string(name);
  auto m = mangled_function(in, name, type, classes, scope, special, functions, objects, compatibility, target, trailing,
                            explicit_object, inherited, named_module, internal_name);
  if (!m) return m;
  return prefix + *m;
}

}  // namespace ycxx::pipeline
