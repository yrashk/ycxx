// Templates (#88): substitution of template arguments into types ([temp.inst], docs/design/ast.md
// §6.3), template argument deduction from a call ([temp.deduct.call], [temp.deduct.type]) and the
// partial ordering of function templates ([temp.func.order], [temp.deduct.partial]).
//
// Template parameters are positional in types (`TTemplateParam{depth, index}`, ast.md §5.1), so
// these are functions of types and argument lists only; what a name means is the caller's.
export module ycxx.sema:templates;

import std;
import ycxx.ast;
import ycxx.interp;
import ycxx.lex;
import :types;

export namespace ycxx::sema {

using ast::TemplateArg;
using ast::TemplateArgKind;

// The depth of the `VDepParam` that stands for a value-dependent expression in a template's
// definition, which only an instantiation evaluates.
inline constexpr u16 dependent_depth = 0x7ffe;

// The arguments a substitution gives, per template-head depth then parameter index (ast.md §5.6);
// a parameter without one stays as it is.
struct Bindings {
  std::vector<std::vector<std::optional<TemplateArg>>> levels;
  // What a placeholder type becomes ([dcl.type.auto.deduct]): the invented parameter deduction
  // works on, then the type it deduced. Without one, a placeholder stays as it is.
  std::optional<QualType> placeholder;

  std::optional<TemplateArg> at(u16 depth, u16 index) const {
    if (depth >= levels.size() || index >= levels[depth].size()) return std::nullopt;
    return levels[depth][index];
  }
  static Bindings of(u16 depth, std::span<const TemplateArg> args) {
    Bindings b;
    b.levels.resize(depth + 1);
    for (const TemplateArg& a : args) b.levels[depth].push_back(a);
    return b;
  }
};

// What deduction needs to know of a call argument ([temp.deduct.call]).
struct ArgShape {
  QualType type{};
  bool lvalue = false;
  bool deducible = true;  // false for an argument that does not supply one type
  std::vector<QualType> overloads{};  // non-template overloads for trial deduction
  // A braced-init-list argument: its elements, each deducing a std::initializer_list<P'>
  // parameter's P' ([temp.deduct.call]/1).
  bool list = false;
  std::vector<ArgShape> elements{};
};

// Evidence from the deduction that was actually attempted. A caller can keep it if no
// candidate is selected. A failed trial inside a successful deduction is never reported.
struct CallDeductionFailure {
  enum class Kind { other, too_few, too_many, argument, conflicting_types };
  struct TypeConflict {
    QualType earlier;
    QualType current;
  };
  Kind kind = Kind::other;
  std::size_t index = 0;  // argument index, or the arity threshold
  std::optional<TypeConflict> conflict = std::nullopt;
};

// How far a deduced A may differ from A at the top of a P/A pair ([temp.deduct.call]/4): with
// `more_cv` it may be more cv-qualified (P was a reference, /4.1); with `qualification` A may be
// a pointer that converts to the deduced A by a qualification conversion (/4.2).
// Only call deduction permits dropping a nonthrowing function specification.
struct Allowance {
  bool more_cv = false;
  bool qualification = false;
  bool function_conversion = false;
};

enum class AliasSubstitution { ordinary, type_default, signature };

// An argument that the receiving template parameter supplies to the supplied template.
// A missing kind means the corresponding argument or parameter does not exist.
struct TemplateHeadMismatch {
  std::size_t position;
  std::optional<TemplateArgKind> supplied;
  std::optional<TemplateArgKind> required;
};

// The explicit binder can return evidence to a caller that will report a committed failure.
// The indices refer to the original argument list and the template's parameter list.
struct TemplateArgumentFailure {
  enum class Reason { extra, missing, kind, template_head, value, conversion };
  Reason reason;
  std::size_t argument;
  std::size_t parameter;
  std::optional<QualType> target = std::nullopt;
  std::optional<TemplateHeadMismatch> head = std::nullopt;
};

class Templates {
  // `substitute_constraint`'s results for the bindings it is substituting now.
  const Bindings* constraint_bindings_ = nullptr;
  std::map<u32, std::optional<ConstId>> constraint_memo_;
  // `substitute_for_satisfaction` is running: an operand that decides its conjunction or
  // disjunction ends it. `substitute_member_constraint`: only an unsatisfied conjunct does.
  enum class SatisfactionOrder : u8 { none, conjunctions, both };
  SatisfactionOrder satisfaction_order_ = SatisfactionOrder::none;

public:
  // `classes` is the unit's class records (#115), which a dependent name's lookup reads.
  Templates(World& w, const Classes& classes) : w_(&w), classes_(&classes) {}

  Types& types() { return w_->types; }
  ast::Interners& ins() { return w_->ins; }

  TemplateArg type_arg(QualType t) { return {TemplateArgKind::type, types().canonical(t), ConstId::none}; }
  TemplateArg value_arg(QualType t, ConstId v) { return {TemplateArgKind::value, types().canonical(Types::unqualified(t)), v}; }

  TemplateArg reference_alternative(const TemplateArg& a) {
    return a.kind == TemplateArgKind::value && a.elems.index != 0 ? ins().seqs.at(a.elems, 0) : a;
  }

  // The supported class-valued parameter profile ([temp.param]). Use a fixed, externally named
  // class so its layout and template parameter object name agree in each translation unit.
  // Attributes on the class or its namespaces (libycxx's visibility) only change the symbols
  // that name a value of it, so native output refuses those (`unit_of`), not the parameter.
  bool structural_class_parameter(QualType t) {
    t = types().canonical(t);
    if (!types().is_class(t) || types().is_dependent(t)) return false;
    EntityId id = types().class_of(t);
    const ClassRec* c = classes_->find(id);
    if (!c || !c->defined || !c->member_declarations_valid || c->union_ || c->user_ctors ||
        c->closure || c->polymorphic || !c->bases.empty() || c->unapplied_layout ||
        !c->destructor_usable || c->trivial_copyability.destructor != CopyOperation::eligible_trivial ||
        c->trivial_copyability.copy_constructor != CopyOperation::eligible_trivial ||
        c->copy_deleted || c->copy_nontrivial())
      return false;
    for (EntityId e = id; e != EntityId::none;) {
      const EntityRec& r = w_->entities.rec(e);
      const std::string_view name = ins().names.spelling(r.name);
      if (r.linkage != ast::Linkage::external || r.templ != EntityId::none ||
          (r.kind != EntityKind::namespace_ && r.kind != EntityKind::class_) ||
          name.empty() || name == "(anonymous)")
        return false;
      e = r.scope;
    }
    return std::ranges::all_of(c->fields, [&](const FieldRec& f) {
      return c->access_of(f.entity) == ast::Access::public_ && types().is_integral(f.type) &&
             !Types::is_volatile(types().canonical(f.type)) && !f.mutable_ && !f.bit_width && !f.no_unique_address;
    });
  }

  bool needs_class_value_check(QualType source, QualType target, ConstId value) {
    // A concrete class argument cannot be relabelled as a different parameter type.
    const auto concrete_class = [&](QualType t) { return types().is_class(t) && !types().is_dependent(t); };
    return concrete_class(source) || concrete_class(target) ||
           (ins().values.is<ast::VAggregate>(value) &&
            types().is_class(ins().values.get<ast::VAggregate>(value).type));
  }

  // The specialization of variable template `templ` for canonical arguments ([temp.spec.general]).
  // `constraints`: a constrained partial specialization's pattern, keyed by its constraints'
  // token fingerprint too (Fable's decision on #234).
  EntityId specialize_variable(EntityId templ, std::span<const TemplateArg> args, Fp128 constraints = {}) {
    const EntityRec& t = w_->entities.rec(templ);
    EntityRec spec{EntityKind::variable, t.name, {}, t.lang, t.linkage, t.first, t.scope};
    spec.templ = templ;
    spec.args.assign(args.begin(), args.end());
    spec.constraints = constraints;
    return w_->entities.entity(std::move(spec));
  }

  // ------------------------------------------------------------ substitution ([temp.inst])

  // `t` with the parameters `b` binds replaced by their arguments. None when that forms a type
  // that cannot exist ([temp.deduct.general]/11): a pointer to a reference, a reference to void, an
  // array of void, references, functions or unknown-bound arrays, a function returning an array
  // or a function, or a parameter of type void. A type parameter's cv-qualifiers are added to its argument
  // ([dcl.type.cv]: on a reference they are dropped).
  std::optional<QualType> substitute(QualType t, const Bindings& b, bool trailing_return = false) {
    TypeRec r = types().rec(t);
    Cv cv = Types::cv(types().canonical(t));
    switch (r.kind) {
    case TypeKind::bit_int: return t;
    case TypeKind::complex: {
      auto elem = substitute(r.inner, b, trailing_return);
      if (!elem) return std::nullopt;
      return types().add_cv(types().complex(*elem), cv);
    }
    case TypeKind::template_param: {
      auto a = b.at(r.depth, r.index);
      if (!a) return t;
      // A placeholder non-type parameter's type is its argument's ([temp.arg.nontype]/1). An
      // operator expression or a dependent qualified name has none until it is formed again.
      if (a->kind == TemplateArgKind::value) {
        // Clang keeps an operator's `decltype` even when its type is known; GCC uses that type.
        const bool unknown = types().is(a->type, Builtin::dependent);
        if ((unknown && ins().values.is<ast::VDepMember>(a->value)) ||
            ((unknown || compatibility != ast::Compatibility::gcc) && is_operator(a->value)))
          return types().add_cv(types().decltype_of_value(a->value), cv);
        return types().add_cv(a->type, cv);
      }
      if (a->kind != TemplateArgKind::type) return std::nullopt;
      return types().add_cv(a->type, cv);
    }
    case TypeKind::class_: {
      const EntityRec rec = w_->entities.rec(r.entity);
      if (!types().is_dependent(t)) return t;
      if (rec.templ == EntityId::none) {
        if (rec.scope == EntityId::none || w_->entities.rec(rec.scope).kind != EntityKind::class_) return t;
        // A known member class of the current instantiation ([temp.dep.type]). Substitute its
        // owner first, so the selected specialization supplies the member ([temp.inst]/3).
        const auto owner = substitute(types().class_type(rec.scope), b);
        if (!owner || !types().is_class(*owner)) return std::nullopt;
        const EntityId cls = types().class_of(*owner);
        if (cls == rec.scope) return t;
        if (types().is_dependent(*owner)) return types().add_cv(types().dep_name(*owner, rec.name), cv);
        return class_member_type(cls, rec.name, cv);
      }
      // `X<T…>`: the specialization for the substituted arguments ([temp.inst]).
      auto args = substitute_args(rec.args, b);
      if (!args) return std::nullopt;
      EntityId templ = rec.templ;
      // A member class template of the current instantiation ([temp.dep.type]): the member of the
      // substituted class's specialization ([temp.mem]/1).
      if (const EntityId scope = w_->entities.rec(templ).scope;
          scope != EntityId::none && w_->entities.rec(scope).kind == EntityKind::class_ &&
          types().is_dependent(types().class_type(scope))) {
        const auto owner = substitute(types().class_type(scope), b);
        if (!owner || !types().is_class(*owner)) return std::nullopt;
        const EntityId cls = types().class_of(*owner);
        if (cls != scope) {
          const NameId name = w_->entities.rec(templ).name;
          if (types().is_dependent(*owner))
            return types().add_cv(types().dep_template(*owner, name, ast::DepNameForm::template_id, *args), cv);
          auto member = member_template_of(cls, name);
          if (!member) return std::nullopt;
          templ = *member;
        }
      }
      // Arguments with an expansion for a parameter that is not a pack are matched now (#2577).
      if (unmatched_arguments(rec.args)) {
        auto t2 = apply_template(templ, *args);
        if (!t2) return std::nullopt;
        return types().add_cv(*t2, cv);
      }
      return types().add_cv(types().class_type(specialize_class(templ, *args)), cv);
    }
    case TypeKind::dep_name: {
      // `typename Q::n`: the member type `n` of the substituted Q, which must be a complete
      // class declaring one ([temp.deduct.general]/11).
      if (r.dep_form == ast::DepNameForm::template_name) return std::nullopt;  // not a type
      auto q = substitute(r.inner, b);
      if (!q) return std::nullopt;
      if (r.dep_form == ast::DepNameForm::template_id) {
        // `typename Q::template n<args>`: Q's member alias template n applied to the arguments
        // ([temp.names]/4, [temp.alias]/2).
        auto args = substitute_args(ins().seqs.elements(r.args), b);
        if (!args) return std::nullopt;
        if (types().is_dependent(*q))
          return types().add_cv(types().dep_template(*q, r.name, ast::DepNameForm::template_id, *args), cv);
        if (!types().is_class(*q)) return std::nullopt;
        auto templ = member_template_of(types().class_of(*q), r.name);
        if (!templ) return std::nullopt;
        auto t2 = apply_template(*templ, *args);
        if (!t2) return std::nullopt;
        return types().add_cv(*t2, cv);
      }
      if (types().is_dependent(*q)) return types().add_cv(types().dep_name(*q, r.name), cv);
      if (!types().is_class(*q)) return std::nullopt;
      // Asked at a point: the class completed there, a specialization instantiated for it
      // ([temp.inst]/2), or the members a class being defined has declared so far.
      return class_member_type(types().class_of(*q), r.name, cv);
    }
    case TypeKind::builtin:
    case TypeKind::enum_:
    case TypeKind::other: return t;
    case TypeKind::placeholder: return b.placeholder ? types().add_cv(*b.placeholder, cv) : t;
    case TypeKind::pointer: {
      auto p = substitute(r.inner, b);
      if (!p || types().is_reference(*p) || types().is_cvref_function(*p)) return std::nullopt;
      return types().add_cv(types().pointer(*p), cv);
    }
    case TypeKind::member_pointer: {
      auto owner = substitute(r.member_owner, b);
      auto member = substitute(r.inner, b);
      if (!owner || !member || !types().valid_member_owner(*owner) || !types().valid_member_type(*member)) return std::nullopt;
      return types().add_cv(types().member_pointer(*owner, *member), cv);
    }
    case TypeKind::reference: {
      auto p = substitute(r.inner, b);
      if (!p || types().is_void(*p) || types().is_cvref_function(*p)) return std::nullopt;
      return r.rvalue_ref ? types().rvalue_ref(*p) : types().lvalue_ref(*p);  // collapsing ([dcl.ref])
    }
    case TypeKind::array: {
      auto e = substitute(r.inner, b);
      if (!e || !types().is_object(*e) || (types().is_array(*e) && types().rec(*e).bound_value == ConstId::none))
        return std::nullopt;
      if (r.bound_value == ConstId::none) return types().array_unknown(*e);
      if (ins().values.is_dependent(r.bound_value)) {
        ConstId value = r.bound_value;
        if (ins().values.is<ast::VDepParam>(r.bound_value)) {
          // A bound that is a non-type parameter.
          auto p = ins().values.get<ast::VDepParam>(r.bound_value);
          auto a = b.at(p.depth, p.index);
          if (!a) return p.depth == dependent_depth ? std::nullopt : std::optional(types().array_dependent(*e, r.bound_value));
          if (a->kind != TemplateArgKind::value) return std::nullopt;
          value = a->value;
        } else {
          // Any other value-dependent bound in a declaration: an operator, `sizeof(T)`, a member
          // constant ([temp.dep.constexpr], #1191), the value of its expression formed again.
          auto a = substitute_arg(value_arg(types().builtin(Builtin::dependent), r.bound_value), b);
          if (!a || a->kind != TemplateArgKind::value) return std::nullopt;
          value = a->value;
        }
        if (ins().values.is_dependent(value)) return types().array_dependent(*e, value);  // still dependent, or a unique value
        if (!ins().values.is<ast::VInt>(value)) return std::nullopt;
        // [dcl.array]/1: a positive converted constant expression of type std::size_t.
        const auto bits = ast::int_bits(ins(), value);
        const auto value_type = ins().values.get<ast::VInt>(value).type;
        const auto builtin = types().builtin_of(value_type);
        if (!builtin || (ast::is_signed(w_->target, *builtin) && ast::is_negative(bits))) return std::nullopt;
        const auto width = ast::width_of(w_->target, w_->target.size_type);
        if (ast::wide::is_zero(bits) || ast::wrap(bits, width, false) != bits) return std::nullopt;
        if (!check_array_fits(*e, bits.lo)) return std::nullopt;
        return types().array_dependent(*e, value);
      }
      if (!check_array_fits(*e, r.bound)) return std::nullopt;
      return types().array(*e, r.bound);
    }
    case TypeKind::function: {
      auto return_type = [&]() -> std::optional<QualType> {
        auto ret = substitute(r.inner, b);
        if (!ret || types().is_array(*ret) || types().is_function(*ret)) return std::nullopt;
        return ret;
      };
      auto ret = trailing_return ? std::optional<QualType>{} : return_type();
      if (!trailing_return && !ret) return std::nullopt;
      std::vector<QualType> ps;
      auto append_parameter = [&](QualType p) {
        if (types().is_void(p) || types().is_cvref_function(p)) return false;
        ps.push_back(types().is_function(p) ? types().pointer(p) : p);
        return true;
      };
      for (QualType p : r.params) {
        // A function parameter pack's type: one parameter for each element ([temp.variadic]/8).
        if (types().kind(p) == TypeKind::pack_expansion) {
          auto xs = substitute_expansion(type_arg(p), b);
          if (!xs) return std::nullopt;
          for (const TemplateArg& x : *xs)
            if (!append_parameter(x.type)) return std::nullopt;
          continue;
        }
        auto s = substitute(p, b);
        if (!s || !append_parameter(*s)) return std::nullopt;
      }
      if (trailing_return) ret = return_type();
      if (!ret) return std::nullopt;
      bool nonthrowing = r.fn_noexcept;
      ConstId parameter = r.fn_noexcept_parameter;
      if (parameter != ConstId::none) {
        auto value = substitute_value(parameter, b);
        if (!value) return std::nullopt;
        if (ins().values.is<ast::VInt>(*value)) {
          nonthrowing = ast::int_bits(ins(), *value).lo != 0;
          parameter = ConstId::none;
        } else {
          parameter = *value;
        }
      }
      return types().function(*ret, ps, r.variadic, r.linkage, r.fn_cv, r.fn_ref, nonthrowing, parameter);
    }
    case TypeKind::dep_spec: {
      // `TT<args>`: the specialization of TT's argument for the substituted arguments, or the
      // same form while TT is not bound to a template ([temp.arg.template]).
      auto args = substitute_args(ins().seqs.elements(r.args), b);
      if (!args) return std::nullopt;
      auto x = b.at(r.depth, r.index);
      if (!x) return types().add_cv(types().dep_spec(r.depth, r.index, r.pack, *args), cv);
      if (x->kind != TemplateArgKind::template_) return std::nullopt;
      if (x->templ == EntityId::none) {
        TypeRec p = types().rec(x->type);
        // `Q::template n` with Q still dependent: `typename Q::template n<args>`.
        if (p.kind == TypeKind::dep_name)
          return types().add_cv(types().dep_template(p.inner, p.name, ast::DepNameForm::template_id, *args), cv);
        return types().add_cv(types().dep_spec(p.depth, p.index, p.pack, *args), cv);
      }
      auto t2 = apply_template(x->templ, *args);
      if (!t2) return std::nullopt;
      return types().add_cv(*t2, cv);
    }
    case TypeKind::deferred_alias: {
      auto args = substitute_args(ins().seqs.elements(r.args), b);
      if (!args) return std::nullopt;
      // Validate the written arguments before the enclosing specialization is interned.
      const auto is_dependent = [&](const TemplateArg& a) { return w_->arg_dependent(a); };
      const bool dependent = std::ranges::any_of(*args, is_dependent);
      const auto use = r.alias_type_default ? AliasSubstitution::type_default : AliasSubstitution::signature;
      const bool check_now = !dependent ||
          (use == AliasSubstitution::signature && !std::ranges::all_of(*args, is_dependent));
      std::optional<QualType> applied;
      if (check_now && !(applied = apply_template(r.entity, *args, use))) return std::nullopt;
      // An expansion with a placeholder for an unrepresented operand is no substitution
      // pattern: the alias read again with the bound arguments gives the type.
      // Without a replay (no `alias_type`), the expansion stays dependent: no type.
      // A written `decltype` (#1269) is no substitution pattern either.
      if (!dependent && (!structural_operand(r.inner) || written_decltype(r.inner)))
        return types().is_dependent(*applied) ? std::nullopt : std::optional(types().add_cv(*applied, cv));
      auto result = substitute(r.inner, b);
      if (!result) return std::nullopt;
      return types().add_cv(dependent ? types().deferred_alias(r.entity, *args, *result, r.alias_type_default) : *result, cv);
    }
    case TypeKind::builtin_spec: {
      auto args = substitute_args(ins().seqs.elements(r.args), b);
      if (!args) return std::nullopt;
      auto t2 = builtin_template(ast::BuiltinTemplate(r.trait), *args);
      if (!t2) return std::nullopt;
      return types().add_cv(*t2, cv);
    }
    case TypeKind::decltype_: {
      // An operand as written stays written with dependent arguments; it has a type only once a
      // declaration is read again with its arguments (#1884, #1269).
      // Where an argument has no written form, the type has none either, as before #1269.
      if (written_value(r.bound_value)) {
        auto v = substitute_written(r.bound_value, b);
        return types().add_cv(v ? types().decltype_of_value(*v) : types().builtin(Builtin::dependent), cv);
      }
      auto a = substitute_arg(value_arg(types().builtin(Builtin::dependent), r.bound_value), b);
      if (!a) return std::nullopt;
      if (types().is(a->type, Builtin::dependent)) return types().add_cv(types().decltype_of_value(a->value), cv);
      return types().add_cv(a->type, cv);
    }
    case TypeKind::pack_expansion: return std::nullopt;  // only in a list, by `substitute_expansion`
    case TypeKind::pack_index: {
      auto x = pack_element(r, b);
      if (!x) return std::nullopt;
      return types().add_cv(*x, cv);
    }
    case TypeKind::transform: {
      auto a = substitute(r.inner, b);
      if (!a) return std::nullopt;
      auto x = transform(lex::TypeTrait(r.trait), *a);
      if (!x) return std::nullopt;
      if (retain_gcc_concrete_transforms && !types().is_dependent(*a))
        return types().add_cv(types().transform(r.trait, *a), cv);
      return types().add_cv(*x, cv);
    }
    }
    return t;
  }

  // ------------------------------------------------------------ built-in templates (docs/EXTENSIONS.md)

  // `__make_integer_seq<Seq, T, N>`, Clang's: `Seq<T, 0, 1, …, N-1>`, for an integral T other
  // than bool and N not negative; a dependent `TBuiltinSpec` while an argument is dependent.
  std::optional<QualType> builtin_template(ast::BuiltinTemplate which, std::span<const TemplateArg> args) {
    if (std::ranges::any_of(args, [&](const TemplateArg& a) { return w_->arg_dependent(a); }))
      return types().builtin_spec(which, args);
    if (args.size() != 3 || args[0].kind != TemplateArgKind::template_ || args[1].kind != TemplateArgKind::type ||
        args[2].kind != TemplateArgKind::value)
      return std::nullopt;
    QualType t = types().canonical(args[1].type);
    if (!types().is_integral(t) || types().is(t, Builtin::bool_)) return std::nullopt;
    // N is a converted constant expression of type T ([temp.arg.nontype]): not narrowed.
    auto nv = converted_value(args[2], t);
    if (!nv || !ins().values.is<ast::VInt>(nv->value)) return std::nullopt;
    ast::Bits128 n = ast::int_bits(ins(), nv->value);
    auto bt = types().builtin_of(t);
    if (bt && ast::is_signed(w_->target, *bt) && ast::is_negative(n)) return std::nullopt;
    constexpr u64 limit = u64(1) << 20;  // beyond any instantiation an implementation would finish
    if (n.hi != 0 || n.lo > limit) return std::nullopt;
    std::vector<TemplateArg> xs{type_arg(t)};
    for (u64 i = 0; i < n.lo; ++i) xs.push_back(value_arg(t, w_->values.integer(t, i)));
    return apply_template(args[0].templ, xs);
  }

  // `T...[I]` with the parameters `b` binds ([dcl.type.pack.index]): the selected element once the
  // pack and the index are known; while the pack is unbound the specifier, and while only the
  // index is dependent the specifier over the pack's elements. In partial ordering a pack's
  // unique stand-in is a pack parameter of its own. An index past the elements, or one at or after
  // an expansion in the pack, fails.
  std::optional<QualType> pack_element(const TypeRec& r, const Bindings& b) {
    auto i = substitute_value(r.bound_value, b);
    if (!i) return std::nullopt;
    if (r.pack) {
      auto es = substitute_args(ins().seqs.elements(r.args), b);
      if (!es) return std::nullopt;
      if (ins().values.is_dependent(*i))
        return types().pack_index(r.inner, *i, ins().intern_seq(std::span<const TemplateArg>(*es)), r.written_index);
      return select_element(*es, *i);
    }
    TypeRec p = types().rec(r.inner);
    auto a = b.at(p.depth, p.index);
    if (!a) return types().pack_index(r.inner, *i, r.written_index);
    if (a->kind == TemplateArgKind::type && types().kind(a->type) == TypeKind::template_param && types().rec(a->type).pack)
      return types().pack_index(types().canonical(a->type), *i, r.written_index);
    if (a->kind != TemplateArgKind::pack) return std::nullopt;
    if (ins().values.is_dependent(*i)) return types().pack_index(r.inner, *i, a->elems, r.written_index);
    return select_element(elements(*a), *i);
  }
  // The element of a pack's arguments at the constant `index`, a type ([dcl.type.pack.index]/2:
  // the index is less than the number of elements). Past `k` known elements, an expansion
  // `U...` of a pack parameter gives `U...[index - k]`, still dependent; another expansion there
  // has no form yet.
  std::optional<QualType> select_element(std::span<const TemplateArg> es, ConstId index) {
    ast::Bits128 v = ast::int_bits(ins(), index);
    auto b = types().builtin_of(ins().values.get<ast::VInt>(index).type);
    if ((b && ast::is_signed(w_->target, *b) && ast::is_negative(v)) || v.hi != 0) return std::nullopt;
    for (std::size_t k = 0; k < es.size(); ++k) {
      if (es[k].kind != TemplateArgKind::type) return std::nullopt;
      TypeRec e = types().rec(es[k].type);
      if (e.kind == TypeKind::pack_expansion) {
        if (k + 1 != es.size() || types().kind(e.inner) != TypeKind::template_param) return std::nullopt;
        ConstId rest = w_->values.integer(types().builtin(Builtin::unsigned_long), v.lo - k);
        return types().pack_index(types().canonical(e.inner), rest);
      }
      if (k == v.lo) return es[k].type;
    }
    return std::nullopt;
  }

  // ------------------------------------------------------------ type-trait built-ins (docs/EXTENSIONS.md)

  // The type a transforming built-in gives for `t`, as the corresponding standard trait's `type`
  // ([meta.trans]); a dependent `TTransform` while `t` is dependent; none where it does not apply
  // (`__underlying_type` of a non-enumeration).
  std::optional<QualType> transform(lex::TypeTrait trait, QualType t) {
    using enum lex::TypeTrait;
    if (types().is_dependent(t)) return types().transform(u8(trait), t);
    QualType c = types().canonical(t);
    auto with_cv = [&](QualType x, Cv keep) { return types().add_cv(Types::unqualified(x), Cv(std::to_underlying(Types::cv(x)) & std::to_underlying(keep))); };
    // An array's cv-qualifiers are its elements' ([basic.type.qualifier]/3).
    auto strip = [&](this auto& self, QualType x, Cv keep) -> QualType {
      if (types().is_array(x)) {
        TypeRec r = types().rec(x);
        QualType e = self(r.inner, keep);
        return r.bound_value == ConstId::none ? types().array_unknown(e) : types().array_dependent(e, r.bound_value);
      }
      return with_cv(x, keep);
    };
    // Whether `x` can be referred to ([defns.referenceable]).
    auto referenceable = [&](QualType x) {
      return !types().is_void(x) && !types().is_cvref_function(x);
    };
    switch (trait) {
    case remove_cv: return strip(c, Cv::none);
    case remove_const: return strip(c, Cv(2));
    case remove_volatile: return strip(c, Cv(1));
    case remove_reference_t: return types().referee(c);
    case remove_cvref: return strip(types().canonical(types().referee(c)), Cv::none);
    case remove_pointer: return types().is_pointer(c) ? types().rec(c).inner : c;
    case add_pointer: {
      QualType x = types().referee(c);
      return referenceable(x) || types().is_void(x) ? types().pointer(x) : c;
    }
    case add_lvalue_reference: return referenceable(c) ? types().lvalue_ref(c) : c;
    case add_rvalue_reference: return referenceable(c) ? types().rvalue_ref(c) : c;
    case remove_extent: return types().is_array(c) ? types().rec(c).inner : c;
    case remove_all_extents: return types().innermost_array_element(c);
    case decay: {
      QualType x = types().canonical(types().referee(c));
      if (types().is_array(x)) return types().pointer(types().rec(x).inner);
      if (types().is_function(x)) return referenceable(x) ? types().pointer(x) : x;
      return Types::unqualified(x);
    }
    case underlying_type: {
      if (!types().is_enum(c)) return std::nullopt;
      const EnumRec* e = classes_->find_enum(types().enum_of(c));
      if (!e || !e->underlying) return std::nullopt;
      return *e->underlying;
    }
    default: return std::nullopt;
    }
  }

  std::optional<ConstId> is_same_value(QualType lhs, QualType rhs) {
    if (!types().is_dependent(lhs) && !types().is_dependent(rhs))
      return w_->values.integer(types().builtin(Builtin::bool_), ins().same_type(lhs, rhs));
    if (!structural_operand(lhs) || !structural_operand(rhs)) return std::nullopt;
    const std::array operands{type_arg(lhs), type_arg(rhs)};
    return ins().intern_value(ast::VDepOp{ast::DepOp::is_same, ins().intern_seq(std::span<const TemplateArg>(operands))});
  }

  std::optional<ConstId> array_rank_value(QualType type) {
    type = types().canonical(type);
    if (types().is_dependent(type)) {
      if (!structural_operand(type)) return std::nullopt;
      const std::array operands{type_arg(type)};
      return ins().intern_value(ast::VDepOp{ast::DepOp::array_rank,
                                           ins().intern_seq(std::span<const TemplateArg>(operands))});
    }
    u64 rank = 0;
    while (types().is_array(type)) {
      ++rank;
      type = types().canonical(types().rec(type).inner);
    }
    return w_->values.integer(types().builtin(w_->target.size_type), rank);
  }

  // The owning token replay checks the concrete multi-operand query.
  std::optional<ConstId> replayed_type_trait_pattern(ast::DepOp op, std::span<const TemplateArg> operands)
    pre(op == ast::DepOp::is_constructible || op == ast::DepOp::is_nothrow_constructible ||
        op == ast::DepOp::is_trivially_constructible ||
        (operands.size() == 2 && (op == ast::DepOp::is_assignable || op == ast::DepOp::is_nothrow_assignable ||
                                  op == ast::DepOp::is_trivially_assignable || op == ast::DepOp::is_convertible ||
                                  op == ast::DepOp::is_nothrow_convertible || op == ast::DepOp::is_base_of ||
                                  op == ast::DepOp::is_virtual_base_of ||
                                  op == ast::DepOp::is_pointer_interconvertible_base_of ||
                                  op == ast::DepOp::is_layout_compatible ||
                                  op == ast::DepOp::reference_constructs_from_temporary ||
                                  op == ast::DepOp::reference_converts_from_temporary)))
  {
    if (!std::ranges::any_of(operands, [&](const TemplateArg& a) { return types().is_dependent(a.type); }) ||
        !std::ranges::all_of(operands, [&](const TemplateArg& a) { return structural_operand(a); })) return std::nullopt;
    return ins().intern_value(ast::VDepOp{op, ins().intern_seq(operands)});
  }

  // A class specialization has the class kind of its primary ([temp.class.general]).
  std::optional<bool> is_union_class(EntityId c) const {
    if (EntityId primary = w_->entities.rec(c).templ; primary != EntityId::none)
      if (auto key = classes_->is_union_class(primary)) return key;
    return classes_->is_union_class(c);
  }

  std::optional<ConstId> unary_trait_value(ast::DepOp op, QualType type)
    pre(op != ast::DepOp::is_same && op != ast::DepOp::logical_not && op != ast::DepOp::logical_and &&
        op != ast::DepOp::is_constructible && op != ast::DepOp::is_nothrow_constructible &&
        op != ast::DepOp::is_trivially_constructible && op != ast::DepOp::is_assignable &&
        op != ast::DepOp::is_nothrow_assignable && op != ast::DepOp::is_trivially_assignable &&
        op != ast::DepOp::is_convertible && op != ast::DepOp::is_nothrow_convertible && op != ast::DepOp::is_base_of &&
        op != ast::DepOp::is_virtual_base_of && op != ast::DepOp::is_pointer_interconvertible_base_of &&
        op != ast::DepOp::is_layout_compatible &&
        op != ast::DepOp::reference_constructs_from_temporary && op != ast::DepOp::reference_converts_from_temporary)
  {
    if (types().is_dependent(type)) {
      if (!structural_operand(type)) return std::nullopt;
      const std::array operands{type_arg(type)};
      return ins().intern_value(ast::VDepOp{op, ins().intern_seq(std::span<const TemplateArg>(operands))});
    }
    bool result = false;
    switch (op) {
    case ast::DepOp::is_reference: result = types().is_reference(type); break;
    case ast::DepOp::is_const:
    case ast::DepOp::is_volatile: {
      // An array has the cv-qualification of its element type ([basic.type.qualifier]).
      QualType element = types().innermost_array_element(types().canonical(type));
      result = op == ast::DepOp::is_const ? Types::is_const(element) : Types::is_volatile(element);
      break;
    }
    case ast::DepOp::is_array: result = types().is_array(type); break;
    case ast::DepOp::is_bounded_array:
    case ast::DepOp::is_unbounded_array:
      if (types().is_array(type)) {
        const bool has_bound = types().rec(type).bound_value != ConstId::none;
        result = has_bound == (op == ast::DepOp::is_bounded_array);
      }
      break;
    case ast::DepOp::is_pointer: result = types().is_pointer(type); break;
    case ast::DepOp::is_function: result = types().is_function(type); break;
    case ast::DepOp::is_object: result = types().is_object(type); break;
    case ast::DepOp::is_enum: result = types().is_enum(type); break;
    case ast::DepOp::is_scoped_enum:
      if (types().is_enum(type)) {
        const EntityId e = types().enum_of(type);
        const auto scoped = defining_enum_is_scoped ? defining_enum_is_scoped(e) : std::nullopt;
        if (scoped) result = *scoped;
        else if (const EnumRec* record = classes_->find_enum(e)) result = record->scoped;
      }
      break;
    case ast::DepOp::is_member_pointer: result = types().is_member_pointer(type); break;
    case ast::DepOp::is_member_object_pointer:
    case ast::DepOp::is_member_function_pointer:
      if (types().is_member_pointer(type)) {
        const bool member_is_function = types().is_function(types().rec(type).inner);
        result = member_is_function == (op == ast::DepOp::is_member_function_pointer);
      }
      break;
    case ast::DepOp::is_union:
    case ast::DepOp::is_class:
      if (types().is_class(type)) {
        auto is_union = is_union_class(types().class_of(type));
        if (!is_union) return std::nullopt;
        result = *is_union == (op == ast::DepOp::is_union);
      }
      break;
    // The token-owning replay checks completeness and diagnoses a concrete operand.
    case ast::DepOp::is_aggregate:
    case ast::DepOp::is_trivially_copyable:
    case ast::DepOp::is_trivial:
    case ast::DepOp::is_pod:
    case ast::DepOp::is_implicit_lifetime:
    case ast::DepOp::has_unique_object_representations:
    case ast::DepOp::is_destructible:
    case ast::DepOp::is_nothrow_destructible:
    case ast::DepOp::is_trivially_destructible:
    case ast::DepOp::is_final:
    case ast::DepOp::is_polymorphic:
    case ast::DepOp::is_abstract:
    case ast::DepOp::has_virtual_destructor:
    case ast::DepOp::is_standard_layout:
    case ast::DepOp::alignof_type:
    case ast::DepOp::sizeof_type:
    case ast::DepOp::array_rank:
    case ast::DepOp::is_empty: return std::nullopt;
    case ast::DepOp::is_same:
    case ast::DepOp::is_constructible:
    case ast::DepOp::is_nothrow_constructible:
    case ast::DepOp::is_trivially_constructible:
    case ast::DepOp::is_assignable:
    case ast::DepOp::is_nothrow_assignable:
    case ast::DepOp::is_trivially_assignable:
    case ast::DepOp::is_convertible:
    case ast::DepOp::is_nothrow_convertible:
    case ast::DepOp::is_base_of:
    case ast::DepOp::is_virtual_base_of:
    case ast::DepOp::is_pointer_interconvertible_base_of:
    case ast::DepOp::is_layout_compatible:
    case ast::DepOp::reference_constructs_from_temporary:
    case ast::DepOp::reference_converts_from_temporary:
    case ast::DepOp::logical_not:
    case ast::DepOp::logical_and: std::unreachable();
    default: std::unreachable();  // the operators (#1748)
    }
    return w_->values.integer(types().builtin(Builtin::bool_), result);
  }

  // `!…!v` over a dependent variable-template-id or concept-id ([temp.dep.constexpr]/2).
  // `structural`: only an operand that substitution can rebuild. Without it, any dependent
  // variable template-id or concept-id, as the bare one is kept (#2646).
  std::optional<ConstId> negated_variable_value(ConstId v, std::size_t negations, bool structural = true)
    pre(negations != 0)
  {
    if (!(ins().values.is<ast::VDepVariable>(v) || ins().values.is<ast::VDepConcept>(v)) ||
        (structural && !structural_value(v)))
      return std::nullopt;
    for (std::size_t i = 0; i < negations; ++i) v = logical_not_value(v);
    return v;
  }

  std::optional<ConstId> conjunction_value(ConstId left, ConstId right) {
    if (!structural_value(left) || !structural_value(right)) return std::nullopt;
    QualType type = types().builtin(Builtin::bool_);
    const std::array operands{value_arg(type, left), value_arg(type, right)};
    return ins().intern_value(ast::VDepOp{ast::DepOp::logical_and, ins().intern_seq(std::span<const TemplateArg>(operands))});
  }

  // Template arguments `args` with the parameters `b` binds replaced by their arguments; a pack's
  // expansions expanded in place ([temp.variadic]/8).
  std::optional<std::vector<TemplateArg>> substitute_args(std::span<const TemplateArg> args, const Bindings& b) {
    std::vector<TemplateArg> out;
    for (const TemplateArg& a : args) {
      // An expansion as written in `TT<Ts...>`, not grouped into a pack: expanded in place.
      if (is_expansion(a)) {
        auto xs = substitute_expansion(a, b);
        if (!xs) return std::nullopt;
        out.insert(out.end(), xs->begin(), xs->end());
        continue;
      }
      if (a.kind != TemplateArgKind::pack) {
        auto s = substitute_arg(a, b);
        if (!s) return std::nullopt;
        out.push_back(*s);
        continue;
      }
      std::vector<TemplateArg> elems;
      for (const TemplateArg& e : ins().seqs.elements(a.elems)) {
        if (is_expansion(e)) {
          auto xs = substitute_expansion(e, b);
          if (!xs) return std::nullopt;
          elems.insert(elems.end(), xs->begin(), xs->end());
        } else {
          auto x = substitute_arg(e, b);
          if (!x) return std::nullopt;
          elems.push_back(*x);
        }
      }
      out.push_back(pack(elems));
    }
    return out;
  }
  // One type or value argument, substituted.
  std::optional<TemplateArg> substitute_arg(const TemplateArg& a, const Bindings& b, bool default_argument = false) {
    // A template: itself, or the argument of the template template parameter it is.
    if (a.kind == TemplateArgKind::template_) {
      if (a.templ == EntityId::none && types().kind(a.type) == TypeKind::dep_name) {
        // `Q::template n` ([temp.names]/4): Q's member template once Q is a class.
        TypeRec r = types().rec(a.type);
        auto q = substitute(r.inner, b);
        if (!q) return std::nullopt;
        if (types().is_dependent(*q))
          return TemplateArg{TemplateArgKind::template_, types().dep_template(*q, r.name, ast::DepNameForm::template_name),
                             ConstId::none};
        if (!types().is_class(*q)) return std::nullopt;
        auto templ = member_template_of(types().class_of(*q), r.name);
        if (!templ) return std::nullopt;
        if (compatibility == ast::Compatibility::gcc && template_decl)
          if (auto decl = template_decl(*templ)) *templ = template_argument_entity(*decl);
        return TemplateArg{TemplateArgKind::template_, QualType{}, ConstId::none, {}, *templ};
      }
      // The injected-class-name written as an argument whose parameter is not yet known
      // (`typename Q::template n<C>`) is the class for a type parameter ([temp.local]/1): its
      // class of the current instantiation is substituted with the rest ([temp.dep.type]).
      if (a.templ != EntityId::none && types().is_class(a.type) && types().is_dependent(a.type)) {
        auto s = substitute(a.type, b);
        if (!s) return std::nullopt;
        TemplateArg out = a;
        out.type = *s;
        if (types().is_class(*s))
          if (const EntityId templ = w_->entities.rec(types().class_of(*s)).templ; templ != EntityId::none) out.templ = templ;
        return out;
      }
      if (a.templ != EntityId::none || types().kind(a.type) != TypeKind::template_param) return a;
      TypeRec r = types().rec(a.type);
      auto x = b.at(r.depth, r.index);
      if (!x) return a;
      if (x->kind != TemplateArgKind::template_) return std::nullopt;
      return *x;
    }
    if (a.kind == TemplateArgKind::type) {
      auto s = substitute(a.type, b);
      if (!s) return std::nullopt;
      return type_arg(*s);
    }
    if (a.kind == TemplateArgKind::value && a.elems.index != 0) {
      std::vector<TemplateArg> alternatives;
      for (const TemplateArg& alternative : ins().seqs.elements(a.elems)) {
        const auto substituted = substitute_arg(alternative, b);
        if (!substituted) return std::nullopt;
        alternatives.push_back(*substituted);
      }
      auto value = substitute_arg(value_arg(a.type, a.value), b);
      TemplateArg argument = value ? *value : value_arg(a.type, ConstId::none);
      argument.elems = ins().intern_seq(std::span<const TemplateArg>(alternatives));
      return argument;
    }
    QualType t = a.type;
    if (types().is_dependent(t))
      if (auto st = substitute(t, b)) t = types().canonical(Types::unqualified(*st));
    if (ins().values.is<ast::VDepParam>(a.value)) {
      const auto& parameter = ins().values.get<ast::VDepParam>(a.value);
      if (auto bound = b.at(parameter.depth, parameter.index)) {
        if (bound->kind != TemplateArgKind::value) return std::nullopt;
        if (types().is_reference(bound->type) || needs_class_value_check(bound->type, t, bound->value) ||
            needs_class_value_check(a.type, t, a.value))
          return converted_value(*bound, t);
      }
    }
    if (ins().values.is<ast::VDepMember>(a.value)) {
      auto value = substitute_member_value(a.value, b);
      if (!value) return std::nullopt;
      // A placeholder parameter's argument keeps the member's own type ([temp.arg.nontype]/1).
      if (types().is_dependent(t) && !ins().values.is_dependent(value->value)) return placeholder_value(*value);
      return converted_value(*value, t);
    }
    if (is_projection(a.value)) {
      auto value = substitute_value(a.value, b);
      if (!value) return std::nullopt;
      if (ins().values.is_dependent(*value)) return value_arg(t, *value);
      // An enumeration constant's value has the underlying type; the conditional has the enumeration's.
      QualType source = ins().values.get<ast::VInt>(*value).type;
      if (ins().values.is<ast::VDepConditional>(a.value) &&
          types().is_enum(ins().values.get<ast::VDepConditional>(a.value).type))
        source = ins().values.get<ast::VDepConditional>(a.value).type;
      return converted_value(value_arg(source, *value), t);
    }
    if (ins().values.is<ast::VDepCall>(a.value)) {
      const auto result_type = ins().values.get<ast::VDepCall>(a.value).result_type;
      if (default_argument && immediate_default_constant && types().is_integral(t) && types().is_integral(result_type))
        return substitute_call_value(a.value, b, t);
      auto value = substitute_call_value(a.value, b);
      if (!value) return std::nullopt;
      if (ins().values.is_dependent(value->value) && !needs_class_value_check(value->type, t, value->value))
        return value_arg(t, value->value);
      return converted_value(*value, t);
    }
    if (ins().values.is<ast::VDepConcept>(a.value)) {
      auto value = substitute_concept_value(a.value, b);
      if (!value) return std::nullopt;
      const QualType source = types().builtin(Builtin::bool_);
      if (ins().values.is_dependent(*value) && !needs_class_value_check(source, t, *value)) return value_arg(t, *value);
      return converted_value(value_arg(source, *value), t);
    }
    if (is_operator(a.value)) {
      auto value = substitute_operator(a.value, b);
      if (!value) return std::nullopt;
      if (ins().values.is_dependent(value->value)) return value_arg(t, value->value);
      // A placeholder parameter's argument keeps the expression's own type ([temp.arg.nontype]/1).
      if (types().is_dependent(t)) return placeholder_value(*value);
      return converted_value(*value, t);
    }
    auto v = substitute_value(a.value, b);
    if (!v) return std::nullopt;
    auto is_predicate = [&](ConstId value) {
      return ins().values.is<ast::VDepOp>(value) && ast::is_predicate(ins().values.get<ast::VDepOp>(value).op);
    };
    if ((is_predicate(a.value) || is_predicate(*v)) && !types().is(t, Builtin::bool_))
      return std::nullopt;
    const bool size_conversion = ins().values.is<ast::VDepSizeofPack>(a.value) ||
        (ins().values.is<ast::VDepOp>(a.value) && ins().values.get<ast::VDepOp>(a.value).op == ast::DepOp::array_rank);
    if (size_conversion && !ins().values.is_dependent(*v))
      return converted_value(value_arg(types().builtin(w_->target.size_type), *v), t);
    if (needs_class_value_check(a.type, t, *v)) return converted_value(value_arg(a.type, *v), t);
    if (ins().values.is<ast::VDepVariable>(a.value) && !ins().values.is_dependent(*v)) {
      QualType source = t;
      if (ins().values.is<ast::VInt>(*v)) source = ins().values.get<ast::VInt>(*v).type;
      if (ins().values.is<ast::VFloat>(*v)) source = ins().values.get<ast::VFloat>(*v).type;
      // An enumeration constant's value has the underlying type; the variable has the
      // enumeration's, which converts to a parameter of that type ([temp.arg.nontype]/1).
      if (ins().values.is<ast::VInt>(*v) && types().is_enum(t))
        if (auto declared = variable_value_type(a.value, b); declared && types().is_enum(*declared)) source = *declared;
      return converted_value(value_arg(source, *v), t);
    }
    return TemplateArg{TemplateArgKind::value, t, *v};
  }
  // Whether `v` is an expression as written for a symbol (`DT <expression> E`, #1884).
  bool written_value(ConstId v) {
    const auto& values = ins().values;
    return values.is<ast::VWrittenOperator>(v) || values.is<ast::VWrittenCallee>(v) ||
           values.is<ast::VWrittenMember>(v) || values.is<ast::VWrittenTrait>(v) || values.is<ast::VWrittenNew>(v) ||
           values.is<ast::VWrittenDelete>(v) || values.is<ast::VWrittenFold>(v) || values.is<ast::VDepExpansion>(v);
  }
  // Whether type `t` holds a `decltype` operand as written.
  bool written_decltype(QualType t) {
    if (!types().is_dependent(t)) return false;
    const TypeRec r = types().rec(t);
    switch (r.kind) {
    case TypeKind::decltype_: return written_value(r.bound_value);
    case TypeKind::pointer:
    case TypeKind::reference:
    case TypeKind::array:
    case TypeKind::dep_name:
    case TypeKind::transform:
    case TypeKind::pack_expansion: return written_decltype(r.inner);
    case TypeKind::deferred_alias: return written_decltype(r.inner);
    case TypeKind::member_pointer: return written_decltype(r.member_owner) || written_decltype(r.inner);
    case TypeKind::function:
      return written_decltype(r.inner) || std::ranges::any_of(r.params, [&](QualType p) { return written_decltype(p); });
    case TypeKind::class_:
    case TypeKind::dep_spec:
    case TypeKind::builtin_spec: {
      const auto args = r.kind == TypeKind::class_ ? w_->entities.rec(r.entity).args : ins().seqs.elements(r.args);
      return std::ranges::any_of(args, [&](const TemplateArg& a) {
        return (a.kind == TemplateArgKind::type && written_decltype(a.type)) ||
               (a.kind == TemplateArgKind::pack && std::ranges::any_of(ins().seqs.elements(a.elems), [&](const TemplateArg& e) {
                  return e.kind == TemplateArgKind::type && written_decltype(e.type);
                }));
      });
    }
    default: return false;
    }
  }
  // An expression as written (`written_value`) with the parameters `b` binds replaced by their
  // arguments, still as written: a signature names an alias template whose `decltype` is mangled
  // as the substituted expression ([temp.alias]/2, Itanium C++ ABI §5.1.5.3; #1269). None where
  // an argument has no written form here.
  std::optional<ConstId> substitute_written(ConstId v, const Bindings& b) {
    auto& values = ins().values;
    const auto each = [&](ast::SeqId<ConstId> seq) -> std::optional<ast::SeqId<ConstId>> {
      std::vector<ConstId> out;
      for (const ConstId e : ins().seqs.elements(seq)) {
        if (e == ConstId::none) {
          out.push_back(e);
          continue;
        }
        auto x = substitute_written(e, b);
        if (!x) return std::nullopt;
        out.push_back(*x);
      }
      return ins().intern_seq(std::span<const ConstId>(out));
    };
    const auto arguments = [&](ast::SeqId<TemplateArg> seq) -> std::optional<ast::SeqId<TemplateArg>> {
      const auto elements = ins().seqs.elements(seq);
      if (elements.empty()) return seq;
      auto out = substitute_args(std::vector<TemplateArg>(elements.begin(), elements.end()), b);
      if (!out) return std::nullopt;
      return ins().intern_seq(std::span<const TemplateArg>(*out));
    };
    const auto type = [&](QualType t) -> std::optional<QualType> {
      if (!types().is_dependent(t)) return t;
      auto x = substitute(t, b);
      if (!x) return std::nullopt;
      return types().canonical(*x);
    };
    if (values.is<ast::VType>(v)) {
      const auto written = values.get<ast::VType>(v);
      auto t = type(types().add_cv(written.type, ast::Cv(written.cv)));
      if (!t) return std::nullopt;
      return ins().intern_value(ast::VType{ast::without_cv(*t), u8(ast::cv_of(*t))});
    }
    if (values.is<ast::VDepParam>(v)) {
      const auto p = values.get<ast::VDepParam>(v);
      const auto a = b.at(p.depth, p.index);
      if (!a) return v;
      if (a->kind != TemplateArgKind::value) return std::nullopt;
      return a->value;
    }
    if (values.is<ast::VWrittenOperator>(v)) {
      auto op = values.get<ast::VWrittenOperator>(v);
      auto operands = each(op.operands);
      if (!operands) return std::nullopt;
      op.operands = *operands;
      return ins().intern_value(op);
    }
    if (values.is<ast::VWrittenCallee>(v)) {
      auto callee = values.get<ast::VWrittenCallee>(v);
      auto args = arguments(callee.arguments);
      if (!args) return std::nullopt;
      callee.arguments = *args;
      if (callee.scope != ConstId::none) {
        auto scope = substitute_written(callee.scope, b);
        if (!scope) return std::nullopt;
        callee.scope = *scope;
      }
      return ins().intern_value(callee);
    }
    if (values.is<ast::VWrittenMember>(v)) {
      auto member = values.get<ast::VWrittenMember>(v);
      auto object = substitute_written(member.object, b);
      auto args = arguments(member.arguments);
      if (!object || !args) return std::nullopt;
      member.object = *object;
      member.arguments = *args;
      return ins().intern_value(member);
    }
    if (values.is<ast::VWrittenTrait>(v)) {
      auto trait = values.get<ast::VWrittenTrait>(v);
      std::vector<QualType> out;
      for (const QualType t : ins().seqs.elements(trait.arguments)) {
        auto x = type(t);
        if (!x) return std::nullopt;
        out.push_back(*x);
      }
      trait.arguments = ins().intern_seq(std::span<const QualType>(out));
      return ins().intern_value(trait);
    }
    if (values.is<ast::VWrittenNew>(v)) {
      auto n = values.get<ast::VWrittenNew>(v);
      auto allocated = type(n.allocated);
      auto placement = each(n.placement);
      auto initializer = each(n.initializer);
      auto bound = n.bound == ConstId::none ? std::optional(n.bound) : substitute_written(n.bound, b);
      if (!allocated || !placement || !initializer || !bound) return std::nullopt;
      n.allocated = *allocated;
      n.placement = *placement;
      n.initializer = *initializer;
      n.bound = *bound;
      return ins().intern_value(n);
    }
    if (values.is<ast::VWrittenDelete>(v)) {
      auto d = values.get<ast::VWrittenDelete>(v);
      auto operand = substitute_written(d.operand, b);
      if (!operand) return std::nullopt;
      d.operand = *operand;
      return ins().intern_value(d);
    }
    if (values.is<ast::VWrittenFold>(v)) {
      auto f = values.get<ast::VWrittenFold>(v);
      auto first = f.first == ConstId::none ? std::optional(f.first) : substitute_written(f.first, b);
      auto second = f.second == ConstId::none ? std::optional(f.second) : substitute_written(f.second, b);
      if (!first || !second) return std::nullopt;
      f.first = *first;
      f.second = *second;
      return ins().intern_value(f);
    }
    if (values.is<ast::VDepExpansion>(v)) {
      // A pack bound to another template's pack expansion (`Args...` for the alias's `A`)
      // becomes that pack in the pattern, which stays an expansion ([temp.variadic]/5).
      Bindings inner = b;
      for (auto& level : inner.levels)
        for (auto& arg : level) {
          if (!arg || arg->kind != TemplateArgKind::pack || ins().seqs.size(arg->elems) != 1) continue;
          const TemplateArg element = ins().seqs.at(arg->elems, 0);
          if (element.kind == TemplateArgKind::type && types().kind(element.type) == TypeKind::pack_expansion)
            arg = type_arg(types().rec(element.type).inner);
          else if (element.kind == TemplateArgKind::value && values.is<ast::VDepExpansion>(element.value))
            arg = TemplateArg{TemplateArgKind::value, element.type, values.get<ast::VDepExpansion>(element.value).pattern};
        }
      auto pattern = substitute_written(values.get<ast::VDepExpansion>(v).pattern, inner);
      if (!pattern) return std::nullopt;
      return ins().intern_value(ast::VDepExpansion{*pattern});
    }
    // Each specialization's closure type is its own ([expr.prim.lambda.closure]).
    if (values.is<ast::VWrittenLambda>(v)) return std::nullopt;
    if (values.is<ast::VWrittenThis>(v) || values.is<ast::VWrittenBuiltin>(v) || values.is<ast::VDepFnParam>(v) ||
        !values.is_dependent(v))
      return v;
    return substitute_value(v, b);
  }

  // A value with the parameters `b` binds replaced. Evaluate dependent operations when their
  // operands are concrete.
  std::optional<ConstId> substitute_value(ConstId v, const Bindings& b) {
    if (ins().values.is<ast::VDepParam>(v)) {
      auto p = ins().values.get<ast::VDepParam>(v);
      auto a = b.at(p.depth, p.index);
      if (!a) return v;
      if (a->kind != TemplateArgKind::value) return std::nullopt;
      return a->value;
    }
    if (ins().values.is<ast::VDepSizeofPack>(v)) {
      auto p = ins().values.get<ast::VDepSizeofPack>(v);
      if (p.elems.index != 0) {
        auto elems = substitute_args(ins().seqs.elements(p.elems), b);
        if (!elems) return std::nullopt;
        return pack_size(ins().intern_seq(std::span<const TemplateArg>(*elems)));
      }
      auto a = b.at(p.depth, p.index);
      if (!a) return v;
      if (a->kind != TemplateArgKind::pack) return std::nullopt;
      return pack_size(a->elems);
    }
    if (ins().values.is<ast::VDepPackIndex>(v)) {
      // `P...[I]`: the element I of P's argument ([expr.prim.pack.index]); one past its elements,
      // or at an expansion among them, fails.
      auto p = ins().values.get<ast::VDepPackIndex>(v);
      auto i = substitute_value(p.at, b);
      if (!i) return std::nullopt;
      ast::SeqId<TemplateArg> elems = p.elems;
      if (p.bound) {
        auto es = substitute_args(ins().seqs.elements(p.elems), b);
        if (!es) return std::nullopt;
        elems = ins().intern_seq(std::span<const TemplateArg>(*es));
      } else if (auto a = b.at(p.depth, p.index)) {
        if (a->kind != TemplateArgKind::pack) return std::nullopt;
        elems = a->elems;
      } else {
        return i == p.at ? v : ins().intern_value(ast::VDepPackIndex{p.depth, p.index, *i});
      }
      // A bound pack and a dependent index: a member template indexing its class's pack.
      if (ins().values.is_dependent(*i)) return ins().intern_value(ast::VDepPackIndex{p.depth, p.index, *i, elems, 1});
      if (!ins().values.is<ast::VInt>(*i)) return std::nullopt;
      const ast::Bits128 n = ast::int_bits(ins(), *i);
      auto ib = types().builtin_of(ins().values.get<ast::VInt>(*i).type);
      if (n.hi != 0 || (ib && ast::is_signed(w_->target, *ib) && ast::is_negative(n))) return std::nullopt;
      const auto es = ins().seqs.elements(elems);
      for (std::size_t k = 0; k < es.size() && k <= n.lo; ++k)
        if (es[k].kind != TemplateArgKind::value || ins().values.is<ast::VDepExpansion>(es[k].value)) return std::nullopt;
      if (n.lo >= es.size()) return std::nullopt;
      return es[n.lo].value;
    }
    if (ins().values.is<ast::VDepMember>(v))
      return substitute_member_value(v, b).transform([](const TemplateArg& a) { return a.value; });
    if (ins().values.is<ast::VDepField>(v)) return substitute_field_value(v, b);
    if (ins().values.is<ast::VDepConditional>(v)) return substitute_conditional_value(v, b, /*evaluate=*/true);
    if (ins().values.is<ast::VDepConcept>(v)) return substitute_concept_value(v, b);
    if (ins().values.is<ast::VDepVariable>(v)) return substitute_variable_value(v, b, variable_constant);
    if (ins().values.is<ast::VDepCall>(v))
      return substitute_call_value(v, b).transform([](const TemplateArg& a) { return a.value; });
    if (is_operator(v)) return substitute_operator(v, b).transform([](const TemplateArg& a) { return a.value; });
    if (ins().values.is<ast::VDepOp>(v)) {
      auto op = ins().values.get<ast::VDepOp>(v);
      switch (op.op) {
      default: return std::nullopt;  // the operators, above
      case ast::DepOp::array_rank: {
        auto operand = substitute_arg(ins().seqs.at(op.operands, 0), b);
        if (!operand) return std::nullopt;
        return array_rank_value(operand->type);
      }
      case ast::DepOp::alignof_type:
      case ast::DepOp::sizeof_type: {
        auto operand = substitute_arg(ins().seqs.at(op.operands, 0), b);
        if (!operand) return std::nullopt;
        // A concept-id's argument or a default argument has no tokens to replay (#2156).
        if (!types().is_dependent(operand->type))
          return layout_constant ? layout_constant(operand->type, op.op == ast::DepOp::alignof_type) : std::nullopt;
        const std::array operands{*operand};
        return ins().intern_value(ast::VDepOp{op.op, ins().intern_seq(std::span<const TemplateArg>(operands))});
      }
      case ast::DepOp::is_constructible:
      case ast::DepOp::is_nothrow_constructible:
      case ast::DepOp::is_trivially_constructible:
      case ast::DepOp::is_assignable:
      case ast::DepOp::is_nothrow_assignable:
      case ast::DepOp::is_trivially_assignable:
      case ast::DepOp::is_convertible:
      case ast::DepOp::is_nothrow_convertible:
      case ast::DepOp::reference_constructs_from_temporary:
      case ast::DepOp::reference_converts_from_temporary:
      case ast::DepOp::is_base_of:
      case ast::DepOp::is_virtual_base_of:
      case ast::DepOp::is_pointer_interconvertible_base_of:
      case ast::DepOp::is_layout_compatible: {
        auto operands = substitute_args(ins().seqs.elements(op.operands), b);
        return operands ? replayed_type_trait_pattern(op.op, *operands) : std::nullopt;
      }
      case ast::DepOp::is_same: {
        auto lhs = substitute_arg(ins().seqs.at(op.operands, 0), b);
        if (!lhs) return std::nullopt;
        auto rhs = substitute_arg(ins().seqs.at(op.operands, 1), b);
        if (!rhs) return std::nullopt;
        return is_same_value(lhs->type, rhs->type);
      }
      case ast::DepOp::logical_not:
      case ast::DepOp::logical_and:
        return substitute_boolean_operand(v, b, BooleanSubstitution::evaluate);
      case ast::DepOp::is_reference:
      case ast::DepOp::is_const:
      case ast::DepOp::is_volatile:
      case ast::DepOp::is_array:
      case ast::DepOp::is_bounded_array:
      case ast::DepOp::is_unbounded_array:
      case ast::DepOp::is_pointer:
      case ast::DepOp::is_function:
      case ast::DepOp::is_enum:
      case ast::DepOp::is_scoped_enum:
      case ast::DepOp::is_union:
      case ast::DepOp::is_class:
      case ast::DepOp::is_member_pointer:
      case ast::DepOp::is_member_object_pointer:
      case ast::DepOp::is_member_function_pointer:
      case ast::DepOp::is_aggregate:
      case ast::DepOp::is_trivially_copyable:
      case ast::DepOp::is_trivial:
      case ast::DepOp::is_pod:
      case ast::DepOp::is_implicit_lifetime:
      case ast::DepOp::has_unique_object_representations:
      case ast::DepOp::is_destructible:
      case ast::DepOp::is_nothrow_destructible:
      case ast::DepOp::is_trivially_destructible:
      case ast::DepOp::is_final:
      case ast::DepOp::is_polymorphic:
      case ast::DepOp::is_abstract:
      case ast::DepOp::has_virtual_destructor:
      case ast::DepOp::is_standard_layout:
      case ast::DepOp::is_empty:
      case ast::DepOp::is_object: {
        auto operand = substitute_arg(ins().seqs.at(op.operands, 0), b);
        if (!operand) return std::nullopt;
        return unary_trait_value(op.op, operand->type);
      }
      }
    }
    return v;
  }

  // `t` with each `typename Q::n` and `typename Q::template n<args>` that `f(Q, n, args)` resolves
  // replaced by what it gives: a member of the current instantiation named with a qualifier, found
  // ([temp.dep.type]/1); `args` is none for a member type.
  using DepNameResolver =
      std::function<std::optional<QualType>(QualType, NameId, std::optional<std::span<const TemplateArg>>)>;
  QualType resolve_dep_names(QualType t, const DepNameResolver& f) {
    TypeRec r = types().rec(t);
    Cv cv = Types::cv(types().canonical(t));
    switch (r.kind) {
    case TypeKind::dep_name: {
      if (r.dep_form == ast::DepNameForm::template_name) return t;
      const QualType inner = resolve_dep_names(r.inner, f);
      if (r.dep_form == ast::DepNameForm::template_id) {
        std::vector<TemplateArg> args = ins().seqs.elements(r.args);
        if (auto m = f(inner, r.name, std::span<const TemplateArg>(args))) return types().add_cv(*m, cv);
        return t;
      }
      if (auto m = f(inner, r.name, std::nullopt)) return types().add_cv(*m, cv);
      return t;
    }
    case TypeKind::pointer: return types().add_cv(types().pointer(resolve_dep_names(r.inner, f)), cv);
    case TypeKind::member_pointer: {
      QualType owner = resolve_dep_names(r.member_owner, f), member = resolve_dep_names(r.inner, f);
      if (!types().valid_member_owner(owner) || !types().valid_member_type(member)) return t;
      return types().add_cv(types().member_pointer(owner, member), cv);
    }
    case TypeKind::reference:
      return r.rvalue_ref ? types().rvalue_ref(resolve_dep_names(r.inner, f)) : types().lvalue_ref(resolve_dep_names(r.inner, f));
    case TypeKind::function: {
      std::vector<QualType> ps;
      for (QualType p : r.params) ps.push_back(resolve_dep_names(p, f));
      return types().function(resolve_dep_names(r.inner, f), ps, r.variadic, r.linkage, r.fn_cv, r.fn_ref, r.fn_noexcept,
                              r.fn_noexcept_parameter);
    }
    default: return t;
    }
  }

  // ------------------------------------------------------------ constraints ([temp.constr])

  // `l op r` of two normal forms (`op` 0: conjunction, 1: disjunction); either may be none.
  ConstId constraint_op(u8 op, ConstId l, ConstId r) {
    if (l == ConstId::none) return r;
    if (r == ConstId::none) return l;
    std::array<ConstId, 2> xs{l, r};
    return ins().intern_value(ast::VConstraint{op, ins().intern_seq(std::span<const ConstId>(xs))});
  }
  // A mapping entry as a template argument, and back.
  TemplateArg mapping_arg(ConstId v) {
    if (ins().values.is<ast::VConstraintTemplate>(v)) return ins().values.get<ast::VConstraintTemplate>(v).argument;
    if (ins().values.is<ast::VConstraintPack>(v)) {
      std::vector<TemplateArg> elements;
      for (ConstId e : ins().seqs.elements(ins().values.get<ast::VConstraintPack>(v).elements))
        elements.push_back(mapping_arg(e));
      return pack(elements);
    }
    if (ins().values.is<ast::VType>(v)) {
      auto t = ins().values.get<ast::VType>(v);
      return type_arg(types().add_cv(t.type, Cv(t.cv)));
    }
    if (ins().values.is<ast::VConstraintEnum>(v)) {
      auto e = ins().values.get<ast::VConstraintEnum>(v);
      return value_arg(e.type, e.value);
    }
    // An integer carries its type; another value takes its parameter's (AtomAnalysis).
    return {TemplateArgKind::value, ins().values.is<ast::VInt>(v) ? ins().values.get<ast::VInt>(v).type : QualType{}, v};
  }
  ConstId mapping_value(const TemplateArg& a) {
    if (a.kind == TemplateArgKind::template_) return ins().intern_value(ast::VConstraintTemplate{a});
    if (a.kind == TemplateArgKind::pack) {
      std::vector<ConstId> elements;
      for (const TemplateArg& e : ins().seqs.elements(a.elems))
        elements.push_back(mapping_value(e));
      return ins().intern_value(ast::VConstraintPack{ins().intern_seq(std::span<const ConstId>(elements))});
    }
    if (a.kind == TemplateArgKind::type) {
      QualType c = types().canonical(a.type);
      return ins().intern_value(ast::VType{Types::unqualified(c), u8(std::to_underlying(Types::cv(c)))});
    }
    if (ins().values.is<ast::VInt>(a.value) && types().is_enum(a.type))
      return ins().intern_value(ast::VConstraintEnum{types().canonical(Types::unqualified(a.type)), a.value});
    return a.value;
  }
  Bindings fold_element_bindings(std::span<const ast::FoldPackBinding> packs, u32 index) {
    Bindings bindings;
    for (const auto& pack : packs) {
      const u16 depth = u16(pack.pack >> 16);
      const u16 parameter = u16(pack.pack);
      if (bindings.levels.size() <= depth) bindings.levels.resize(depth + 1);
      auto& level = bindings.levels[depth];
      if (level.size() <= parameter) level.resize(parameter + 1);
      level[parameter] = ins().seqs.at(pack.elements, index);
    }
    return bindings;
  }

  // A normal form with the parameters `b` binds replaced in its atoms' mappings
  // ([temp.constr.normal]/1.4); none when a mapping cannot be formed, which in a concept-id is
  // ill-formed.
  std::optional<ConstId> substitute_constraint(ConstId c, const Bindings& b) {
    if (c == ConstId::none) return c;
    // A normal form shares its subformulas: the atoms of a concept that two others name are one
    // value. Each is substituted once for each bindings (#1653).
    if (constraint_bindings_ != &b) {
      auto saved = std::exchange(constraint_memo_, {});
      const Bindings* outer = std::exchange(constraint_bindings_, &b);
      auto r = substitute_constraint(c, b);
      constraint_memo_ = std::move(saved);
      constraint_bindings_ = outer;
      return r;
    }
    if (auto it = constraint_memo_.find(std::to_underlying(c)); it != constraint_memo_.end()) return it->second;
    auto r = substitute_constraint_once(c, b);
    constraint_memo_.emplace(std::to_underlying(c), r);
    return r;
  }
  // The same, for checking whether the result is satisfied, and only for that: as
  // [temp.constr.op] checks the operands in order, an operand that decides a conjunction or a
  // disjunction stands for it.
  std::optional<ConstId> substitute_for_satisfaction(ConstId c, const Bindings& b) {
    return substitute_in_order(c, b, SatisfactionOrder::both);
  }
  // A non-template member's requires-clause in a class template specialization, as subsumption
  // compares it: substituted whole, except after a conjunct that is not satisfied, which then
  // stands for its conjunction (#2170). The member is not viable, so nothing compares that form,
  // and a later conjunct's mapping is not instantiated ([temp.constr.op]/2). A form that can still
  // be satisfied is the whole one, which subsumption compares ([temp.constr.order]).
  std::optional<ConstId> substitute_member_constraint(ConstId c, const Bindings& b) {
    return substitute_in_order(c, b, SatisfactionOrder::conjunctions);
  }
  // A non-template member's requires-clause `form` in the specialization whose arguments `b`
  // binds, unsubstituted until the member is used ([temp.inst]/17, #2178): satisfaction
  // substitutes it in order (`substitute_for_satisfaction`), subsumption by
  // `substitute_member_constraint` (`comparable_constraint`).
  ConstId bound_constraint(ConstId form, const Bindings& b) {
    if (form == ConstId::none) return form;
    std::vector<TemplateArg> args;
    std::vector<u32> slots;
    for (std::size_t depth = 0; depth < b.levels.size(); ++depth)
      for (std::size_t index = 0; index < b.levels[depth].size(); ++index)
        if (const auto& a = b.levels[depth][index]) {
          args.push_back(*a);
          slots.push_back(u32(depth) << 16 | u32(index));
        }
    if (args.empty()) return form;
    return ins().intern_value(ast::VBoundConstraint{form, ins().intern_seq(std::span<const TemplateArg>(args)),
                                                    ins().intern_seq(std::span<const u32>(slots))});
  }
  Bindings bound_bindings(const ast::VBoundConstraint& c) {
    Bindings b;
    const auto args = ins().seqs.elements(c.args);
    const auto slots = ins().seqs.elements(c.slots);
    for (std::size_t i = 0; i < slots.size(); ++i) {
      const u16 depth = u16(slots[i] >> 16);
      const u16 index = u16(slots[i]);
      if (b.levels.size() <= depth) b.levels.resize(depth + 1);
      if (b.levels[depth].size() <= index) b.levels[depth].resize(index + 1);
      b.levels[depth][index] = args[i];
    }
    return b;
  }
  // `c` as subsumption compares it: a member's bound requires-clause substituted
  // (`substitute_member_constraint`); a mapping that cannot be formed leaves it unsatisfiable.
  ConstId comparable_constraint(ConstId c) {
    if (c == ConstId::none || !ins().values.is<ast::VBoundConstraint>(c) || constraint_dependent(c)) return c;
    return substitute_member_constraint(c, Bindings{}).value_or(
        ins().intern_value(ast::VConstraint{1, ins().intern_seq(std::span<const ConstId>{})}));
  }
  std::optional<ConstId> substitute_in_order(ConstId c, const Bindings& b, SatisfactionOrder order) {
    auto saved_memo = std::exchange(constraint_memo_, {});
    const Bindings* outer = std::exchange(constraint_bindings_, &b);
    const auto saved_order = std::exchange(satisfaction_order_, order);
    auto r = substitute_constraint(c, b);
    satisfaction_order_ = saved_order;
    constraint_bindings_ = outer;
    constraint_memo_ = std::move(saved_memo);
    return r;
  }
  // The substitution itself, of one subformula.
  std::optional<ConstId> substitute_constraint_once(ConstId c, const Bindings& b) {
    if (ins().values.is<ast::VBoundConstraint>(c)) {
      auto bound = ins().values.get<ast::VBoundConstraint>(c);
      const auto args = ins().seqs.elements(bound.args);
      // Still dependent (a specialization named in a template): `b` substitutes its arguments.
      if (std::ranges::any_of(args, [&](const TemplateArg& a) { return w_->arg_dependent(a); })) {
        if (b.levels.empty()) return c;
        const auto mapped = substitute_args(args, b);
        if (!mapped) return std::nullopt;
        bound.args = ins().intern_seq(std::span<const TemplateArg>(*mapped));
        return ins().intern_value(bound);
      }
      // The member is used: its own arguments substitute the clause, in the current order.
      return substitute_constraint(bound.form, bound_bindings(bound));
    }
    if (ins().values.is<ast::VConceptParameter>(c)) {
      auto ref = ins().values.get<ast::VConceptParameter>(c);
      const auto parameter = substitute_arg(ref.parameter, b);
      const auto args = substitute_args(ins().seqs.elements(ref.arguments), b);
      if (!parameter || !args) return std::nullopt;
      if (parameter->templ == EntityId::none) {
        ref.parameter = *parameter;
        ref.arguments = ins().intern_seq(std::span<const TemplateArg>(*args));
        return ins().intern_value(ref);
      }
      const auto decl = template_decl ? template_decl(parameter->templ) : std::nullopt;
      if (!decl || decl->kind != ast::DeclKind::concept_) return std::nullopt;
      const auto shape = ins().seqs.elements(decl->template_params);
      const auto full = complete_concept_arguments(*decl, shape, *args);
      if (!full) return std::nullopt;
      return substitute_constraint(decl->constraints, Bindings::of(shape.empty() ? 0 : shape.front().depth, *full));
    }
    if (ins().values.is<ast::VFoldConstraint>(c)) {
      auto fold = ins().values.get<ast::VFoldConstraint>(c);
      auto expression = substitute_constraint(fold.expression, b);
      if (!expression) return std::nullopt;
      fold.expression = *expression;
      // Defer each pack element's substitution. Bindings for other parameters can be
      // applied to the normalized operand once, independently of the pack length.
      Bindings operand_bindings = b;
      auto bound_packs = ins().seqs.elements(fold.bound);
      std::vector<u32> packs;
      for (u32 key : ins().seqs.elements(fold.packs)) {
        const u16 depth = u16(key >> 16);
        const u16 index = u16(key);
        const auto bound = b.at(depth, index);
        const bool already_bound = std::ranges::any_of(bound_packs, [key](const auto& entry) { return entry.pack == key; });
        if (!bound || already_bound) {
          packs.push_back(key);
          continue;
        }
        if (bound->kind != TemplateArgKind::pack) return ins().intern_value(fold);
        if (!w_->arg_dependent(*bound)) {
          bound_packs.push_back({key, bound->elems});
          operand_bindings.levels[depth][index].reset();
          packs.push_back(key);
          continue;
        }
        if (ins().seqs.size(bound->elems) != 1) return ins().intern_value(fold);
        const TemplateArg argument = ins().seqs.at(bound->elems, 0);
        if (!is_expansion(argument)) return ins().intern_value(fold);
        const TemplateArg pattern = pattern_of(argument);
        operand_bindings.levels[depth][index] = pattern;
        const auto refs = own_packs(pattern);
        if (refs.size() != 1) return ins().intern_value(fold);
        const auto [d, i] = refs.front();
        const u32 mapped = u32(d) << 16 | i;
        if (!std::ranges::contains(packs, mapped)) packs.push_back(mapped);
      }
      auto operand = substitute_constraint(fold.operand, operand_bindings);
      if (!operand) return std::nullopt;
      if (fold.expand_concepts && !bound_packs.empty() && packs.size() == bound_packs.size()) {
        // [temp.constr.normal] forms the normal form of the individual concept
        // arguments before checking either subsumption or satisfaction.
        const auto count = ins().seqs.size(bound_packs.front().elements);
        if (std::ranges::any_of(bound_packs, [&](const auto& pack) { return ins().seqs.size(pack.elements) != count; }))
          return std::nullopt;
        std::vector<ConstId> elements;
        for (u32 index = 0; index < count; ++index) {
          auto mapped = substitute_constraint(*operand, fold_element_bindings(bound_packs, index));
          if (!mapped) return std::nullopt;
          elements.push_back(*mapped);
        }
        return ins().intern_value(ast::VConstraint{fold.op, ins().intern_seq(std::span<const ConstId>(elements))});
      }
      fold.operand = *operand;
      fold.packs = ins().intern_seq(std::span<const u32>(packs));
      fold.bound = ins().intern_seq(std::span<const ast::FoldPackBinding>(bound_packs));
      return ins().intern_value(fold);
    }
    if (ins().values.is<ast::VConstraint>(c)) {
      auto v = ins().values.get<ast::VConstraint>(c);
      std::vector<ConstId> ops;
      for (ConstId o : ins().seqs.elements(v.operands)) {
        auto s = substitute_constraint(o, b);
        if (!s) return std::nullopt;
        ops.push_back(*s);
        // [temp.constr.op]/2,3: an unsatisfied operand of a conjunction (a satisfied one of a
        // disjunction) decides it, and the later operands' mappings are not substituted, where
        // an instantiation could be ill-formed (#2156).
        const bool decides = satisfaction_order_ == SatisfactionOrder::both ||
                             (satisfaction_order_ == SatisfactionOrder::conjunctions && v.op == 0);
        if (decides && satisfied_constraint && !constraint_dependent(*s))
          if (const auto decided = satisfied_constraint(*s); decided && *decided == (v.op == 1)) return *s;
      }
      return ins().intern_value(ast::VConstraint{v.op, ins().intern_seq(std::span<const ConstId>(ops))});
    }
    auto a = ins().values.get<ast::VAtom>(c);
    std::vector<ConstId> m;
    for (ConstId e : ins().seqs.elements(a.mapping)) {
      if (e == ConstId::none) {
        m.push_back(e);
        continue;
      }
      auto s = [&]() -> std::optional<ConstId> {
        if (ins().values.is<ast::VConstraintTemplate>(e))
          return substitute_arg(mapping_arg(e), b).transform([&](const auto& arg) { return mapping_value(arg); });
        if (ins().values.is<ast::VConstraintPack>(e)) {
          const std::array args{mapping_arg(e)};
          return substitute_args(args, b).transform([&](const auto& mapped) { return mapping_value(mapped.front()); });
        }
        if (ins().values.is<ast::VType>(e))
          return substitute_arg(mapping_arg(e), b).transform([&](const TemplateArg& arg) { return mapping_value(arg); });
        if (ins().values.is<ast::VDepParam>(e)) {
          auto p = ins().values.get<ast::VDepParam>(e);
          if (auto arg = b.at(p.depth, p.index); arg && arg->kind == TemplateArgKind::value)
            return mapping_value(*arg);
        }
        if (ins().values.is<ast::VDepMember>(e))
          return substitute_member_value(e, b).transform([&](const TemplateArg& arg) { return mapping_value(arg); });
        if (ins().values.is<ast::VDepCall>(e))
          return substitute_call_value(e, b).transform([&](const TemplateArg& arg) { return mapping_value(arg); });
        if (ins().values.is<ast::VDepVariable>(e))
          return substitute_variable_value(e, b, [&](EntityId spec) -> std::optional<ConstId> {
            if (auto global = variable_global ? variable_global(spec) : std::nullopt; global && global->value)
              return mapping_value(value_arg(types().referee(global->type), *global->value));
            return variable_constant ? variable_constant(spec) : std::nullopt;
          });
        return substitute_value(e, b);
      }();
      // An invalid mapping leaves the atom unsatisfied ([temp.constr.atomic]/3): an empty
      // disjunction, false.
      if (!s) return ins().intern_value(ast::VConstraint{1, ins().intern_seq(std::span<const ConstId>{})});
      m.push_back(*s);
    }
    a.mapping = ins().intern_seq(std::span<const ConstId>(m));
    return ins().intern_value(a);
  }
  std::optional<std::vector<TemplateArg>> complete_concept_arguments(
      const ast::DeclSema& decl, std::span<const ast::TemplateParamSema> parameters, std::span<const TemplateArg> arguments) {
    const auto written = flatten(arguments);
    auto saved = std::exchange(explicit_packs_, {});
    std::vector<std::optional<TemplateArg>> mapped(parameters.size());
    const bool fits = explicit_into(parameters, written, mapped);
    explicit_packs_ = std::move(saved);
    return fits ? complete(decl, parameters, std::move(mapped)) : std::nullopt;
  }

  // A normalized constraint contains a concept-dependent constraint ([temp.constr.concept]).
  bool concept_dependent_constraint(ConstId c) {
    if (ins().values.is<ast::VConceptParameter>(c)) return true;
    if (ins().values.is<ast::VFoldConstraint>(c))
      return concept_dependent_constraint(ins().values.get<ast::VFoldConstraint>(c).operand);
    if (ins().values.is<ast::VConstraint>(c))
      return std::ranges::any_of(ins().seqs.elements(ins().values.get<ast::VConstraint>(c).operands),
                                 [&](ConstId operand) { return concept_dependent_constraint(operand); });
    return false;
  }

  // Whether an atom's mapping still names a template parameter: its satisfaction waits for them.
  bool constraint_dependent(ConstId c) {
    if (c == ConstId::none) return false;
    if (ins().values.is<ast::VBoundConstraint>(c))
      return std::ranges::any_of(ins().seqs.elements(ins().values.get<ast::VBoundConstraint>(c).args),
                                 [&](const TemplateArg& a) { return w_->arg_dependent(a); });
    if (ins().values.is<ast::VConceptParameter>(c)) {
      const auto ref = ins().values.get<ast::VConceptParameter>(c);
      return w_->arg_dependent(ref.parameter) ||
             std::ranges::any_of(ins().seqs.elements(ref.arguments), [&](const auto& a) { return w_->arg_dependent(a); });
    }
    if (ins().values.is<ast::VFoldConstraint>(c)) {
      const auto fold = ins().values.get<ast::VFoldConstraint>(c);
      if (fold.expression != ConstId::none) return constraint_dependent(fold.expression);
      return ins().seqs.size(fold.packs) != ins().seqs.size(fold.bound);
    }
    if (ins().values.is<ast::VConstraint>(c))
      return std::ranges::any_of(ins().seqs.elements(ins().values.get<ast::VConstraint>(c).operands),
                                 [&](ConstId o) { return constraint_dependent(o); });
    for (ConstId e : ins().seqs.elements(ins().values.get<ast::VAtom>(c).mapping))
      if (e != ConstId::none && w_->arg_dependent(mapping_arg(e))) return true;
    return false;
  }
  // Whether normal form `p` subsumes `q` ([temp.constr.order]/1): each disjunctive clause of p's
  // disjunctive normal form subsumes each conjunctive clause of q's conjunctive normal form, a
  // clause subsuming another when they share an atom. Past a fixed number of clauses neither
  // subsumes, deterministically.
  bool subsumes(ConstId p, ConstId q) {
    p = comparable_constraint(p);
    q = comparable_constraint(q);
    if (q == ConstId::none) return true;
    if (p == ConstId::none) return false;
    auto dnf = clauses(p, 1);
    auto cnf = clauses(q, 0);
    if (!dnf || !cnf) return false;
    for (const auto& pi : *dnf)
      for (const auto& qj : *cnf)
        if (std::ranges::none_of(pi, [&](ConstId a) {
              return std::ranges::any_of(qj, [&](ConstId b) { return constraint_element_subsumes(a, b); });
            })) return false;
    return true;
  }

private:
  bool constraint_element_subsumes(ConstId a, ConstId b) {
    if (a == b) return true;
    if (!ins().values.is<ast::VFoldConstraint>(a) || !ins().values.is<ast::VFoldConstraint>(b)) return false;
    const auto x = ins().values.get<ast::VFoldConstraint>(a);
    const auto y = ins().values.get<ast::VFoldConstraint>(b);
    if (x.op != y.op || x.legacy || y.legacy) return false;
    const auto packs = ins().seqs.elements(y.packs);
    return std::ranges::any_of(ins().seqs.elements(x.packs), [&](u32 p) { return std::ranges::contains(packs, p); }) &&
           subsumes(x.operand, y.operand);
  }

  // The clauses of `c`'s disjunctive (`outer` 1) or conjunctive (`outer` 0) normal form, each a
  // set of atoms; none past the budget.
  std::optional<std::vector<std::vector<ConstId>>> clauses(ConstId c, u8 outer) {
    constexpr std::size_t budget = 65536;
    if (ins().values.is<ast::VAtom>(c) || ins().values.is<ast::VFoldConstraint>(c) ||
        ins().values.is<ast::VConceptParameter>(c) || ins().values.is<ast::VBoundConstraint>(c))
      return std::vector<std::vector<ConstId>>{{c}};
    auto v = ins().values.get<ast::VConstraint>(c);
    // No operands (an atom whose mapping was invalid, false): no clause beside the others, or one
    // empty clause in every combination.
    if (ins().seqs.size(v.operands) == 0)
      return v.op == outer ? std::vector<std::vector<ConstId>>{} : std::vector<std::vector<ConstId>>{{}};
    std::vector<std::vector<ConstId>> acc;
    bool first = true;
    for (ConstId o : ins().seqs.elements(v.operands)) {
      auto sub = clauses(o, outer);
      if (!sub) return std::nullopt;
      if (v.op == outer) {  // the outer operator: the clauses side by side
        acc.insert(acc.end(), sub->begin(), sub->end());
      } else if (first) {  // the inner operator: every combination
        acc = std::move(*sub);
      } else {
        std::vector<std::vector<ConstId>> next;
        for (const auto& x : acc)
          for (const auto& y : *sub) {
            std::vector<ConstId> z = x;
            for (ConstId a : y)
              if (!std::ranges::contains(z, a)) z.push_back(a);
            next.push_back(std::move(z));
          }
        acc = std::move(next);
      }
      first = false;
      if (acc.size() > budget) return std::nullopt;
    }
    return acc;
  }

public:
  // ------------------------------------------------------------ packs ([temp.variadic])

  // A template-head's parameters as arguments, as the current instantiation and the primary
  // template's own argument list have them ([temp.dep.type]): a pack's is its expansion.
  std::vector<TemplateArg> own_args(std::span<const ast::TemplateParamSema> params) {
    std::vector<TemplateArg> r;
    for (const ast::TemplateParamSema& p : params) {
      TemplateArg a = p.kind == TemplateArgKind::type       ? type_arg(p.type)
                      : p.kind == TemplateArgKind::template_ ? TemplateArg{
                          TemplateArgKind::template_, p.type, ConstId::none, {}, EntityId::none, p.concept_template}
                      : value_arg(p.type, ins().intern_value(ast::VDepParam{p.depth, p.index}));
      if (p.pack) {
        std::array<TemplateArg, 1> e{expansion_of(a)};
        a = pack(e);
      }
      r.push_back(a);
    }
    return r;
  }
  // A pack of `elems`, each canonical as identity compares them (ast.md §5.6).
  TemplateArg pack(std::span<const TemplateArg> elems) {
    for (const TemplateArg& e : elems) {
      // BOOTSTRAP: contracts: a predicate naming a member goes through a local (STATUS).
      bool canonical = e.kind == TemplateArgKind::value || types().canonical(e.type) == e.type;
      contract_assert(canonical);
    }
    return {TemplateArgKind::pack, QualType{}, ConstId::none, ins().intern_seq(elems)};
  }
  std::vector<TemplateArg> elements(const TemplateArg& a) { return ins().seqs.elements(a.elems); }
  ConstId pack_size(ast::SeqId<TemplateArg> elems) {
    const auto args = ins().seqs.elements(elems);
    if (std::ranges::any_of(args, [&](const TemplateArg& a) { return is_expansion(a); }))
      return ins().intern_value(ast::VDepSizeofPack{0, 0, elems});
    return w_->values.integer(types().builtin(w_->target.size_type), args.size());
  }
  bool is_expansion(const TemplateArg& a) {
    if (a.kind == TemplateArgKind::template_) return a.templ == EntityId::none && types().kind(a.type) == TypeKind::pack_expansion;
    return a.kind == TemplateArgKind::type ? types().kind(a.type) == TypeKind::pack_expansion
                                           : a.kind == TemplateArgKind::value && ins().values.is<ast::VDepExpansion>(a.value);
  }
  // The expansion of `pattern` as a pack element.
  TemplateArg expansion_of(const TemplateArg& pattern) {
    if (pattern.kind == TemplateArgKind::type) return type_arg(types().pack_expansion(pattern.type));
    if (pattern.kind == TemplateArgKind::template_)
      return {TemplateArgKind::template_, types().pack_expansion(pattern.type), ConstId::none, {},
              EntityId::none, pattern.concept_template};
    return {TemplateArgKind::value, pattern.type, ins().intern_value(ast::VDepExpansion{pattern.value}), pattern.elems};
  }
  // An expansion's pattern, as an argument of its kind.
  TemplateArg pattern_of(const TemplateArg& e) {
    if (e.kind == TemplateArgKind::type) return type_arg(types().rec(e.type).inner);
    if (e.kind == TemplateArgKind::template_)
      return {TemplateArgKind::template_, types().rec(e.type).inner, ConstId::none, {}, EntityId::none, e.concept_template};
    return {TemplateArgKind::value, e.type, ins().values.get<ast::VDepExpansion>(e.value).pattern, e.elems};
  }
  // The template parameters a type or value names, by (depth, index). Without `nested`, not those
  // of an expansion inside it, which that expansion expands ([temp.variadic]/5): an expansion's
  // own packs.
  void params_in(QualType t, std::vector<std::pair<u16, u16>>& out, bool nested = true) {
    TypeRec r = types().rec(t);
    switch (r.kind) {
    case TypeKind::template_param: out.push_back({r.depth, r.index}); return;
    case TypeKind::class_:
      for (const TemplateArg& a : w_->entities.rec(r.entity).args) params_in(a, out, nested);
      return;
    case TypeKind::array:
      if (r.bound_value != ConstId::none) params_in(r.bound_value, out, nested);
      params_in(r.inner, out, nested);
      return;
    case TypeKind::pack_expansion:
      if (nested) params_in(r.inner, out, nested);
      return;
    case TypeKind::pack_index:
      // `T...[I]` uses up its pack: it is not an unexpanded pack of an enclosing pattern.
      if (r.pack)
        for (const TemplateArg& a : ins().seqs.elements(r.args)) params_in(a, out, nested);
      else if (nested)
        params_in(r.inner, out, nested);
      params_in(r.bound_value, out, nested);
      return;
    case TypeKind::dep_name:
    case TypeKind::deferred_alias:
      params_in(r.inner, out, nested);
      for (const TemplateArg& a : ins().seqs.elements(r.args)) params_in(a, out, nested);
      return;
    case TypeKind::pointer:
    case TypeKind::reference:
    case TypeKind::transform: params_in(r.inner, out, nested); return;
    case TypeKind::decltype_: params_in(r.bound_value, out, nested); return;
    case TypeKind::member_pointer:
      params_in(r.member_owner, out, nested);
      params_in(r.inner, out, nested);
      return;
    case TypeKind::function:
      if (r.fn_noexcept_parameter != ConstId::none) params_in(r.fn_noexcept_parameter, out, nested);
      params_in(r.inner, out, nested);
      for (QualType p : r.params) params_in(p, out, nested);
      return;
    case TypeKind::dep_spec:
      out.push_back({r.depth, r.index});
      [[fallthrough]];
    case TypeKind::builtin_spec:
      for (const TemplateArg& a : ins().seqs.elements(r.args)) params_in(a, out, nested);
      return;
    default: return;
    }
  }
  void params_in(ConstId v, std::vector<std::pair<u16, u16>>& out, bool nested = true) {
    if (ins().values.is<ast::VDepParam>(v)) out.push_back({ins().values.get<ast::VDepParam>(v).depth, ins().values.get<ast::VDepParam>(v).index});
    else if (nested && ins().values.is<ast::VDepExpansion>(v)) params_in(ins().values.get<ast::VDepExpansion>(v).pattern, out, nested);
    else if (ins().values.is<ast::VDepVariable>(v))
      for (const TemplateArg& a : ins().seqs.elements(ins().values.get<ast::VDepVariable>(v).args)) params_in(a, out, nested);
    else if (ins().values.is<ast::VDepMember>(v))
      params_in(ins().values.get<ast::VDepMember>(v).qualifier, out, nested);
    else if (ins().values.is<ast::VDepField>(v))
      params_in(ins().values.get<ast::VDepField>(v).object, out, nested);
    else if (ins().values.is<ast::VDepConditional>(v))
      for (const TemplateArg& a : ins().seqs.elements(ins().values.get<ast::VDepConditional>(v).operands)) params_in(a, out, nested);
    else if (ins().values.is<ast::VDepConcept>(v))
      for (const TemplateArg& a : ins().seqs.elements(ins().values.get<ast::VDepConcept>(v).args)) params_in(a, out, nested);
    else if (ins().values.is<ast::VDepCall>(v))
      for (const TemplateArg& a : ins().seqs.elements(ins().values.get<ast::VDepCall>(v).args)) params_in(a, out, nested);
    else if (ins().values.is<ast::VDepOp>(v))
      for (const TemplateArg& a : ins().seqs.elements(ins().values.get<ast::VDepOp>(v).operands)) params_in(a, out, nested);
    else if (ins().values.is<ast::VDepPackIndex>(v)) {  // the pack is used up: not its parameter
      const auto p = ins().values.get<ast::VDepPackIndex>(v);
      if (p.bound)
        for (const TemplateArg& a : ins().seqs.elements(p.elems)) params_in(a, out, nested);
      params_in(p.at, out, nested);
    }
  }
  void params_in(const TemplateArg& a, std::vector<std::pair<u16, u16>>& out, bool nested = true) {
    if (a.kind == TemplateArgKind::type) params_in(a.type, out, nested);
    else if (a.kind == TemplateArgKind::value) {
      params_in(a.value, out, nested);
      if (a.elems.index != 0) params_in(reference_alternative(a).value, out, nested);
    }
    else if (a.kind == TemplateArgKind::template_) {
      if (a.templ == EntityId::none) params_in(a.type, out, nested);
    }
    else
      for (const TemplateArg& e : elements(a)) params_in(e, out, nested);
  }
  // The packs an expansion's pattern names, not those an expansion inside it expands.
  std::vector<std::pair<u16, u16>> own_packs(const TemplateArg& pattern) {
    std::vector<std::pair<u16, u16>> refs;
    params_in(pattern, refs, false);
    return refs;
  }
  // The bindings of an expansion's `i`-th element: each of its packs `refs` bound in `b` as its
  // `i`-th element.
  Bindings element(const Bindings& b, std::size_t i, std::span<const std::pair<u16, u16>> refs) {
    Bindings r = b;
    for (auto [d, k] : refs) {
      if (d >= r.levels.size() || k >= r.levels[d].size()) continue;
      auto& a = r.levels[d][k];
      if (a && a->kind == TemplateArgKind::pack) {
        std::vector<TemplateArg> es = elements(*a);
        a = i < es.size() ? std::optional(es[i]) : std::nullopt;
      }
    }
    return r;
  }
  // The length of the packs an expansion's pattern names that `b` binds: none when it binds none;
  // a failure when two differ ([temp.variadic]/7).
  std::optional<std::optional<std::size_t>> expansion_length(const TemplateArg& pattern, const Bindings& b) {
    std::vector<std::pair<u16, u16>> refs = own_packs(pattern);
    std::optional<std::size_t> n;
    for (auto [d, i] : refs)
      if (auto a = b.at(d, i); a && a->kind == TemplateArgKind::pack) {
        std::size_t m = ins().seqs.size(a->elems);
        if (n && *n != m) return std::nullopt;
        n = m;
      }
    return n;
  }
  // An expansion `pattern...` substituted: one argument for each element of the packs it names,
  // or, when `b` binds none of them, the expansion with its other parameters substituted.
  std::optional<std::vector<TemplateArg>> substitute_expansion(const TemplateArg& e, const Bindings& b) {
    TemplateArg pattern = pattern_of(e);
    auto n = expansion_length(pattern, b);
    if (!n) return std::nullopt;
    if (!*n) {
      auto s = substitute_arg(pattern, b);
      if (!s) return std::nullopt;
      return std::vector<TemplateArg>{expansion_of(*s)};
    }
    std::vector<TemplateArg> out;
    std::vector<std::pair<u16, u16>> refs = own_packs(pattern);
    for (std::size_t i = 0; i < **n; ++i) {
      Bindings bi = element(b, i, refs);
      // An element that is itself an expansion `U...`, as when an alias template's pack takes
      // a function template's (`format_string<Args...>`): the pattern expands over U's pattern,
      // and the result stays an expansion for U's own substitution ([temp.alias]/2,
      // [temp.variadic]/5). Expanding it here would nest a pack (#2518).
      bool expands = false;
      for (auto [d, k] : refs)
        if (auto a = bi.at(d, k); a && is_expansion(*a)) {
          bi.levels[d][k] = pattern_of(*a);
          expands = true;
        }
      auto s = substitute_arg(pattern, bi);
      if (!s) return std::nullopt;
      out.push_back(expands ? expansion_of(*s) : *s);
    }
    return out;
  }
  // A list of arguments with its packs' elements in place, as deduction compares them
  // ([temp.deduct.type]/9).
  std::vector<TemplateArg> flatten(std::span<const TemplateArg> args) {
    std::vector<TemplateArg> r;
    for (const TemplateArg& a : args) {
      if (a.kind != TemplateArgKind::pack) {
        r.push_back(a);
        continue;
      }
      std::vector<TemplateArg> es = elements(a);
      r.insert(r.end(), es.begin(), es.end());
    }
    return r;
  }

  // Whether `t` names a parameter of the template-head at `depth`: whether deduction can learn
  // anything from it.
  bool mentions(QualType t, u16 depth) {
    TypeRec r = types().rec(t);
    switch (r.kind) {
    case TypeKind::template_param: return r.depth == depth;
    // A template argument that is a non-deduced context ([temp.deduct.type]/5: `typename
    // Q<T>::n`, an expression naming T) teaches deduction nothing: `F<typename Q<T>::n>` takes
    // part only as a conversion ([temp.deduct.call]/1, [temp.arg.explicit]/7).
    case TypeKind::class_:
      return std::ranges::any_of(w_->entities.rec(r.entity).args, [&](const TemplateArg& a) { return mentions(a, depth); });
    case TypeKind::pack_expansion: return mentions(r.inner, depth);
    case TypeKind::pack_index:
    case TypeKind::decltype_: return false;  // a non-deduced context ([temp.deduct.type]/5)
    case TypeKind::dep_spec:
      return r.depth == depth ||
             std::ranges::any_of(ins().seqs.elements(r.args), [&](const TemplateArg& a) { return mentions(a, depth); });
    case TypeKind::array:
      if (r.bound_value != ConstId::none && ins().values.is<ast::VDepParam>(r.bound_value) &&
          ins().values.get<ast::VDepParam>(r.bound_value).depth == depth)
        return true;
      return mentions(r.inner, depth);
    case TypeKind::pointer:
    case TypeKind::reference: return mentions(r.inner, depth);
    case TypeKind::member_pointer: return mentions(r.member_owner, depth) || mentions(r.inner, depth);
    case TypeKind::function:
      if (r.fn_noexcept_parameter != ConstId::none &&
          ins().values.get<ast::VDepParam>(r.fn_noexcept_parameter).depth == depth)
        return true;
      return mentions(r.inner, depth) || std::ranges::any_of(r.params, [&](QualType p) { return mentions(p, depth); });
    default: return false;
    }
  }
  // Whether template argument `a` of a P names a parameter of depth `depth` where `deduce_arg`
  // can learn it: a type that `mentions` it, the parameter itself as a value or template, or an
  // expansion of one.
  bool mentions(const TemplateArg& a, u16 depth) {
    if (is_expansion(a)) return mentions(pattern_of(a), depth);
    switch (a.kind) {
    case TemplateArgKind::type: return mentions(a.type, depth);
    case TemplateArgKind::pack:
      return std::ranges::any_of(elements(a), [&](const TemplateArg& e) { return mentions(e, depth); });
    case TemplateArgKind::template_:
      return a.templ == EntityId::none && types().kind(a.type) == TypeKind::template_param &&
             types().rec(a.type).depth == depth;
    case TemplateArgKind::value:
      return ins().values.is<ast::VDepParam>(a.value) && ins().values.get<ast::VDepParam>(a.value).depth == depth;
    }
    return false;
  }

  // A type's cv-qualifiers; an array's are its elements' ([basic.type.qualifier]/3).
  Cv element_cv(QualType t) {
    TypeRec r = types().rec(t);
    return r.kind == TypeKind::array ? element_cv(r.inner) : Types::cv(types().canonical(t));
  }
  // `t` without the cv-qualifiers `c`, taken from an array's elements.
  QualType remove_element_cv(QualType t, Cv c) {
    TypeRec r = types().rec(t);
    if (r.kind == TypeKind::array) {
      QualType e = remove_element_cv(r.inner, c);
      return r.bound_value == ConstId::none ? types().array_unknown(e) : types().array_dependent(e, r.bound_value);
    }
    QualType u = types().canonical(t);
    return types().add_cv(Types::unqualified(u), Cv(std::to_underlying(Types::cv(u)) & ~std::to_underlying(c)));
  }

  // ------------------------------------------------------------ deduction ([temp.deduct.type])

private:
  struct Deductions {
    struct ArrayBound {
      u16 type_index;
      TemplateArg argument;
    };
    std::vector<std::optional<TemplateArg>> arguments;
    // An array bound supplies its parameter's declared type only as a fallback. Keep both
    // deductions together until ordinary deductions are combined ([temp.deduct.type]/2).
    std::map<u16, ArrayBound> array_bounds;
    bool checking_partial_declaration = false;
    bool record_type_conflicts = false;
    std::optional<CallDeductionFailure::TypeConflict> type_conflict;

    explicit Deductions(std::size_t size) : arguments(size) {}
    explicit Deductions(std::vector<std::optional<TemplateArg>> values) : arguments(std::move(values)) {}
  };

  bool merge_array_bounds(Deductions& out, std::span<const ast::TemplateParamSema> params) {
    for (const auto& [index, bound] : out.array_bounds) {
      auto& type = out.arguments[bound.type_index];
      if (!type) type = type_arg(bound.argument.type);
      const auto target = substitute(params[index].type, bindings(params[index].depth, out.arguments));
      if (!target || (!types().is_dependent(*target) && !types().is_integral(*target))) return false;
      const auto value = converted_value(bound.argument, *target);
      if (!value || !bind(out.arguments, index, *value)) return false;
    }
    return true;
  }

public:
  // Placeholder type deduction compares one invented type parameter, with no template-head.
  bool deduce(QualType p, QualType a, u16 depth, std::vector<std::optional<TemplateArg>>& out, Allowance allow = {}) {
    Deductions result(std::move(out));
    const bool matched = deduce(p, a, depth, result, allow);
    out = std::move(result.arguments);
    return matched;
  }

private:
  // Deduces the parameters of depth `depth` in `p` from `a` ([temp.deduct.type]), into `out`.
  // Other template parameters (the unique types of partial ordering) are types like any other.
  bool deduce(QualType p, QualType a, u16 depth, Deductions& out, Allowance allow = {}) {
    QualType pc = types().canonical(p), ac = types().canonical(a);
    Cv cp = Types::cv(pc), ca = Types::cv(ac);
    TypeRec pr = types().rec(pc);
    if (pr.kind == TypeKind::deferred_alias) return deduce(types().add_cv(pr.inner, cp), a, depth, out, allow);
    // A bare parameter takes a deferred alias as it is, which keeps the alias's identity when
    // partial ordering substitutes the deduced arguments back ([temp.alias]/2, [temp.func.order]).
    if (TypeRec ar = types().rec(ac);
        ar.kind == TypeKind::deferred_alias && !(pr.kind == TypeKind::template_param && pr.depth == depth))
      return deduce(p, types().add_cv(ar.inner, ca), depth, out, allow);
    // `typename Q::n` and dependent decltype operands are non-deduced contexts
    // ([temp.deduct.type]/5), as is a built-in's result.
    // A pack-index-specifier is one too ([temp.deduct.type]/5).
    if (pr.kind == TypeKind::dep_name || pr.kind == TypeKind::transform || pr.kind == TypeKind::pack_index ||
        pr.kind == TypeKind::decltype_)
      return true;
    if (partial_deduction_ && pr.kind == TypeKind::builtin && pr.builtin == Builtin::dependent) return true;
    if (pr.kind == TypeKind::template_param && pr.depth == depth) {
      // A placeholder non-type parameter's type (`decltype(X)`) is deduced only from X's
      // argument ([temp.arg.nontype]/1): here it is a non-deduced context ([temp.deduct.type]/5).
      if (pr.index < head_.size() && head_[pr.index].depth == depth && head_[pr.index].kind == TemplateArgKind::value)
        return true;
      // `cv T` from `cv' A`: T is A without cv, or with the cv `cv'` has beyond `cv`. An array's
      // cv-qualifiers are its elements' ([basic.type.qualifier]/3): `const T` from `const char[2]`
      // is `char[2]`.
      if (!within(cp, element_cv(ac)) && !allow.more_cv) return false;
      return bind_deduced_type(out, pr, type_arg(remove_element_cv(ac, cp)));
    }
    if (pr.kind == TypeKind::builtin_spec) return true;  // a built-in's result: non-deduced
    if (!(cp == ca || (allow.more_cv && within(ca, cp)))) return false;
    TypeRec ar = types().rec(ac);
    // [temp.deduct.type]/8: `TT<args>` from a class template specialization: TT is its template,
    // and the arguments are deduced from that template's specialization for `args` (which fills
    // its defaults: `TT<int>` from `V<int, int>`).
    if (pr.kind == TypeKind::dep_spec && pr.depth == depth && ar.kind == TypeKind::class_) {
      const EntityRec& spec = w_->entities.rec(ar.entity);
      if (spec.templ == EntityId::none) return false;
      if (!bind(out.arguments, pr.index, {TemplateArgKind::template_, QualType{}, ConstId::none, {}, spec.templ})) return false;
      std::vector<TemplateArg> pargs = ins().seqs.elements(pr.args);
      // `TT<Ts...>`: the expansion takes the specialization's arguments as they are.
      if (std::ranges::any_of(flatten(pargs), [&](const TemplateArg& x) { return is_expansion(x); }))
        return deduce_args(pargs, spec.args, depth, out);
      auto own = apply_template(spec.templ, pargs);
      if (!own || !types().is_class(*own)) return false;
      const EntityRec& o = w_->entities.rec(types().class_of(*own));
      if (o.templ != spec.templ) return false;
      return deduce_args(o.args, spec.args, depth, out);
    }
    // From another `TT'<args>` (a unique one, in partial ordering): TT is TT'.
    if (pr.kind == TypeKind::dep_spec && pr.depth == depth && ar.kind == TypeKind::dep_spec) {
      if (!bind(out.arguments, pr.index, {TemplateArgKind::template_, types().template_param(ar.depth, ar.index, ar.pack), ConstId::none}))
        return false;
      return deduce_args(ins().seqs.elements(pr.args), ins().seqs.elements(ar.args), depth, out);
    }
    if (pr.kind != ar.kind) return false;
    switch (pr.kind) {
    case TypeKind::dep_spec:
      return pr.depth == ar.depth && pr.index == ar.index && pr.pack == ar.pack &&
             deduce_args(ins().seqs.elements(pr.args), ins().seqs.elements(ar.args), depth, out);
    case TypeKind::builtin_spec: return true;
    case TypeKind::template_param: return pr.depth == ar.depth && pr.index == ar.index && pr.pack == ar.pack;
    case TypeKind::dep_name:
      return types().canonical(pr.inner) == types().canonical(ar.inner) && pr.name == ar.name && pr.dep_form == ar.dep_form &&
             pr.args == ar.args;
    case TypeKind::transform: return pr.trait == ar.trait && types().canonical(pr.inner) == types().canonical(ar.inner);
    case TypeKind::decltype_: return pr.bound_value == ar.bound_value;  // non-deduced, above
    case TypeKind::pack_index:  // non-deduced, above
      return pr.inner == ar.inner && pr.bound_value == ar.bound_value && pr.written_index == ar.written_index &&
             pr.pack == ar.pack && pr.args == ar.args;
    case TypeKind::placeholder: return pr.decltype_auto == ar.decltype_auto;
    case TypeKind::builtin: return pr.builtin == ar.builtin;
    case TypeKind::bit_int: return pr.bitint_width == ar.bitint_width && pr.bitint_signed == ar.bitint_signed;
    case TypeKind::complex: return deduce(pr.inner, ar.inner, depth, out);
    case TypeKind::class_:
      if (pr.entity == ar.entity) return true;
      return deduce_specialization(pr.entity, ar.entity, depth, out);
    case TypeKind::enum_: return pr.entity == ar.entity;
    case TypeKind::pointer:
      // Under /4.2 the pointee may be less cv-qualified in A: a qualification conversion adds it,
      // at a deeper level only below a const one ([conv.qual]).
      return deduce(pr.inner, ar.inner, depth, out,
                    {.more_cv = allow.qualification,
                     .qualification = allow.qualification && Types::is_const(types().canonical(pr.inner)),
                     .function_conversion = allow.function_conversion && types().is_function(pr.inner)});
    case TypeKind::member_pointer:
      return deduce(pr.member_owner, ar.member_owner, depth, out) && deduce(pr.inner, ar.inner, depth, out);
    case TypeKind::reference: return pr.rvalue_ref == ar.rvalue_ref && deduce(pr.inner, ar.inner, depth, out);
    case TypeKind::array:
      // [temp.deduct.type]/8: `T[i]`, a non-type parameter deduced from the bound.
      if (pr.bound_value != ConstId::none && ins().values.is<ast::VDepParam>(pr.bound_value)) {
        auto p = ins().values.get<ast::VDepParam>(pr.bound_value);
        if (p.depth == depth) {
          // A known bound, or in partial ordering a unique value ([temp.func.order]/3).
          if (ar.bound_value == ConstId::none) return false;
          if (ins().values.is<ast::VDepParam>(ar.bound_value) && ins().values.get<ast::VDepParam>(ar.bound_value).depth == depth)
            return false;
          if (!ins().values.is<ast::VInt>(ar.bound_value) && !ins().values.is<ast::VDepParam>(ar.bound_value)) return false;
          QualType size = types().canonical(types().builtin(w_->target.size_type));
          ConstId bound = ar.bound_value;
          if (compatibility == ast::Compatibility::gcc && !head_.empty() && head_.front().depth == depth &&
              p.index < head_.size() && head_[p.index].placeholder == ast::Placeholder::auto_ &&
              ins().values.is<ast::VInt>(bound)) {
            // GCC deduces a signed int for a bare auto parameter inferred from an array bound.
            const auto bits = ast::int_bits(ins(), bound);
            if (ast::wrap(bits, ast::width_of(w_->target, Builtin::int_), true) != bits) return false;
            size = types().builtin(Builtin::int_);
            bound = ast::int_value(ins(), w_->target, size, bits);
          }
          if (!deduce_array_bound(out, depth, p.index, value_arg(size, bound))) return false;
          return deduce(pr.inner, ar.inner, depth, out, {.more_cv = allow.more_cv});
        }
      }
      // [temp.deduct.type]/5.3: a bound that is any other expression naming a parameter being
      // deduced is a non-deduced context; substitution checks it against the argument (#1191).
      if (pr.bound_value != ConstId::none && ins().values.is_dependent(pr.bound_value) &&
          !ins().values.is<ast::VDepParam>(pr.bound_value) && pr.bound_value != ar.bound_value &&
          ar.bound_value != ConstId::none && [&] {
            std::vector<std::pair<u16, u16>> refs;
            params_in(pr.bound_value, refs);
            return std::ranges::any_of(refs, [&](auto ref) { return ref.first == depth; });
          }())
        return deduce(pr.inner, ar.inner, depth, out, {.more_cv = allow.more_cv});
      // An array's cv-qualifiers are its elements' ([basic.type.qualifier]/3).
      return pr.bound == ar.bound && pr.bound_value == ar.bound_value &&
             deduce(pr.inner, ar.inner, depth, out, {.more_cv = allow.more_cv});
    case TypeKind::function: {
      if (pr.variadic != ar.variadic || pr.fn_cv != ar.fn_cv || pr.fn_ref != ar.fn_ref) return false;
      if (pr.fn_noexcept_parameter != ConstId::none) {
        const auto parameter = ins().values.get<ast::VDepParam>(pr.fn_noexcept_parameter);
        if (parameter.depth == depth) {
          ConstId value = ar.fn_noexcept_parameter;
          if (value == ConstId::none) value = ast::bool_value(ins(), ar.fn_noexcept);
          if (!bind(out.arguments, parameter.index, value_arg(types().builtin(Builtin::bool_), value))) return false;
        } else if (pr.fn_noexcept_parameter != ar.fn_noexcept_parameter) {
          return false;
        }
      } else if (ar.fn_noexcept_parameter != ConstId::none ||
                 (pr.fn_noexcept != ar.fn_noexcept && !(allow.function_conversion && ar.fn_noexcept))) {
        return false;
      }
      if (!deduce(pr.inner, ar.inner, depth, out)) return false;
      std::vector<TemplateArg> ps, as;
      for (QualType q : pr.params) ps.push_back(type_arg(q));
      for (QualType q : ar.params) as.push_back(type_arg(q));
      return deduce_list(ps, as, depth, out);
    }
    case TypeKind::pack_expansion: return deduce(pr.inner, ar.inner, depth, out);
    case TypeKind::deferred_alias: return false;  // matched using the expanded type above
    case TypeKind::other: return false;
    }
    return false;
  }

  bool bind_deduced_type(Deductions& out, const TypeRec& parameter, const TemplateArg& argument) {
    if (out.checking_partial_declaration && parameter.index < out.arguments.size()) {
      auto& binding = out.arguments[parameter.index];
      if (binding && *binding != argument) {
        // The declaration check substitutes an arbitrary type for each parameter solely to
        // test whether it can be deduced. A typed value can restrict that parameter to a
        // concrete type, as with `C<A<N>, T>` when `A` declares a `long` parameter.
        const auto synthetic = type_arg(types().template_param(unique_depth, parameter.index, parameter.pack));
        if (argument == synthetic) return true;
        if (*binding == synthetic) binding.reset();
      }
    }
    if (bind(out.arguments, parameter.index, argument)) return true;
    if (out.record_type_conflicts && parameter.index < out.arguments.size()) {
      const auto& earlier = out.arguments[parameter.index];
      if (earlier && earlier->kind == TemplateArgKind::type && argument.kind == TemplateArgKind::type)
        out.type_conflict = {earlier->type, argument.type};
    }
    return false;
  }

  // Fixed and placeholder parameter types still use the existing value deduction. A dependent
  // type parameter shared with another deduced context is filled after all P/A pairs are matched.
  bool deduce_array_bound(Deductions& out, u16 depth, u16 index, TemplateArg bound) {
    if (index < head_.size() && head_[index].depth == depth && !head_[index].pack &&
        head_[index].placeholder == ast::Placeholder::none) {
      const TypeRec type = types().rec(types().canonical(head_[index].type));
      if (type.kind == TypeKind::template_param && type.depth == depth && !type.pack &&
          type.index < head_.size() && head_[type.index].kind == TemplateArgKind::type) {
        const auto [it, inserted] = out.array_bounds.try_emplace(index, Deductions::ArrayBound{type.index, bound});
        return inserted || it->second.argument == bound;
      }
    }
    return bind(out.arguments, index, bound);
  }

public:
  // The specialization of class template `templ` for `args` ([temp.spec.general]): its entity is
  // the template and the canonical arguments (§B1.5).
  EntityId specialize_class(EntityId templ, std::span<const TemplateArg> args, Fp128 constraints = {}) {
    const EntityRec& t = w_->entities.rec(templ);
    EntityRec r{EntityKind::class_, t.name, {}, LangLinkage::cxx, t.linkage, t.first, t.scope};
    r.templ = templ;
    r.args.assign(args.begin(), args.end());
    r.constraints = constraints;
    return w_->entities.entity(std::move(r));
  }

private:
  // `TT<args…>` from a specialization of the same class template ([temp.deduct.type]/8): each
  // argument from the corresponding one, a type by `deduce`, a value parameter by binding.
  bool deduce_specialization(EntityId p, EntityId a, u16 depth, Deductions& out) {
    const EntityRec& pr = w_->entities.rec(p);
    const EntityRec& ar = w_->entities.rec(a);
    if (pr.templ == EntityId::none || pr.templ != ar.templ) return false;
    return deduce_args(pr.args, ar.args, depth, out);
  }
  // Template argument list `p` from `a`, argument by argument ([temp.deduct.type]/8): also how a
  // partial specialization matches a specialization ([temp.spec.partial.match]/2).
  bool deduce_args(std::span<const TemplateArg> p, std::span<const TemplateArg> a, u16 depth,
                   Deductions& out) {
    return deduce_list(flatten(p), flatten(a), depth, out);
  }
  // A list of P arguments from a list of A arguments, packs' elements in place: pairwise, then a
  // trailing expansion of P from the remaining ones; an expansion of P that is not last makes the
  // list a non-deduced context ([temp.deduct.type]/9, /10).
  bool deduce_list(std::span<const TemplateArg> p, std::span<const TemplateArg> a, u16 depth,
                   Deductions& out) {
    auto first = std::ranges::find_if(p, [&](const TemplateArg& x) { return is_expansion(x); });
    std::size_t fixed = static_cast<std::size_t>(first - p.begin());
    if (first != p.end() && fixed + 1 != p.size()) return true;
    if (first == p.end() ? a.size() != p.size() : a.size() < fixed) return false;
    for (std::size_t i = 0; i < fixed; ++i)
      if (is_expansion(a[i]) || !deduce_arg(p[i], a[i], depth, out)) return false;
    if (first == p.end()) return true;
    return deduce_expansion(pattern_of(*first), a.subspan(fixed), depth, out);
  }
  // One argument from one ([temp.deduct.type]/8): a type by `deduce`, a non-type parameter by
  // binding, another value by equality.
  bool deduce_arg(const TemplateArg& x, const TemplateArg& y, u16 depth, Deductions& out) {
    if (x.kind != y.kind) return false;
    if (x.kind == TemplateArgKind::type) return deduce(x.type, y.type, depth, out);
    if (x.kind == TemplateArgKind::pack) return deduce_list(elements(x), elements(y), depth, out);
    // A template template parameter from a template ([temp.deduct.type]/8: `TT`); a template
    // only from itself.
    if (x.kind == TemplateArgKind::template_) {
      if (is_expansion(x) && is_expansion(y)) return deduce_arg(pattern_of(x), pattern_of(y), depth, out);
      if (x.templ == EntityId::none && types().kind(x.type) == TypeKind::template_param) {
        TypeRec r = types().rec(x.type);
        if (r.depth == depth) return bind(out.arguments, r.index, y);
      }
      if (x.templ != EntityId::none || y.templ != EntityId::none) return x.templ == y.templ;
      return types().canonical(x.type) == types().canonical(y.type);
    }
    if (ins().values.is<ast::VDepParam>(x.value) && ins().values.get<ast::VDepParam>(x.value).depth == depth) {
      const u16 index = ins().values.get<ast::VDepParam>(x.value).index;
      if (needs_class_value_check(y.type, x.type, y.value)) {
        if (index >= head_.size()) return false;
        // An element of a placeholder pack deduces its own type, as a placeholder parameter does.
        if (head_[index].pack && head_[index].placeholder == ast::Placeholder::none) return false;
        auto value = head_[index].placeholder != ast::Placeholder::none ? placeholder_value(y, head_[index].placeholder)
                                                                        : converted_value(y, head_[index].type);
        return value && bind(out.arguments, index, *value);
      }
      // The enclosing template may have converted the written argument to its own
      // parameter's type. Deduce from that value's type using our parameter's declaration.
      if (index < head_.size() && head_[index].depth == depth && head_[index].placeholder == ast::Placeholder::none) {
        const QualType declared = Types::unqualified(types().canonical(head_[index].type));
        if (mentions(declared, depth) && !deduce(declared, Types::unqualified(types().canonical(y.type)), depth, out))
          return false;
      }
      return bind(out.arguments, index, y);
    }
    if (is_expansion(x) && is_expansion(y)) return deduce_arg(pattern_of(x), pattern_of(y), depth, out);
    // An expression naming parameters is a non-deduced context ([temp.deduct.type]). The
    // specialized type or substituted partial pattern is checked once the bindings are known.
    if (ins().values.is<ast::VDepOp>(x.value) || ins().values.is<ast::VDepVariable>(x.value) ||
        ins().values.is<ast::VDepCall>(x.value) || ins().values.is<ast::VDepSizeofPack>(x.value))
      return true;
    return x.value == y.value;
  }
  // The packs an expansion's `pattern` names, each from the arguments `a` in turn: every
  // element deduced as a parameter of its own, the others agreeing across elements
  // ([temp.deduct.type]/9). A pack whose leading elements were specified explicitly is extended
  // past them: as many leading arguments are theirs ([temp.arg.explicit]/9).
  bool deduce_expansion(const TemplateArg& pattern, std::span<const TemplateArg> a, u16 depth,
                        Deductions& out, Allowance allow = {},
                        std::optional<std::size_t>* failed_element = nullptr) {
    std::vector<u16> packs;
    for (auto [d, i] : own_packs(pattern))
      if (d == depth && i < out.arguments.size() && is_pack_ref(pattern, depth, i) && !std::ranges::contains(packs, i))
        packs.push_back(i);
    std::map<u16, std::vector<TemplateArg>> elems;
    std::size_t skip = 0;
    for (u16 k : packs)
      if (explicit_packs_.contains(k) && out.arguments[k] && out.arguments[k]->kind == TemplateArgKind::pack) {
        elems[k] = elements(*out.arguments[k]);
        skip = std::max(skip, elems[k].size());
      }
    for (std::size_t j = skip; j < a.size(); ++j) {
      Deductions tmp = out;
      for (u16 k : packs) tmp.arguments[k] = std::nullopt;
      bool ok = is_expansion(a[j]) ? deduce_arg(pattern, pattern_of(a[j]), depth, tmp)
                                   : (pattern.kind == TemplateArgKind::type && a[j].kind == TemplateArgKind::type
                                          ? deduce(pattern.type, a[j].type, depth, tmp, allow)
                                          : deduce_arg(pattern, a[j], depth, tmp));
      if (!ok) {
        out.type_conflict = tmp.type_conflict;
        if (failed_element) *failed_element = j;
        return false;
      }
      out.array_bounds = std::move(tmp.array_bounds);
      for (std::size_t k = 0; k < out.arguments.size(); ++k) {
        if (std::ranges::contains(packs, k)) continue;
        if (tmp.arguments[k] && !out.arguments[k]) out.arguments[k] = tmp.arguments[k];
      }
      for (u16 k : packs) {
        // A pattern that deduces no element of a pack is a non-deduced context for it
        // ([temp.deduct.type]/5): another list deduces it, or nothing does.
        if (!tmp.arguments[k]) {
          if (j == skip && !explicit_packs_.contains(k)) return true;
          return false;
        }
        elems[k].push_back(is_expansion(a[j]) ? expansion_of(*tmp.arguments[k]) : *tmp.arguments[k]);
      }
    }
    for (u16 k : packs) {
      TemplateArg p = pack(elems[k]);
      if (out.arguments[k] && *out.arguments[k] != p && !explicit_packs_.contains(k)) return false;
      out.arguments[k] = p;
      explicit_packs_.erase(k);  // extended once; another list must agree with it
    }
    return true;
  }
  // Whether parameter `i` of the head at `depth` is a pack: by the head being deduced when it is
  // known; else a type parameter marked so, or a non-type one in a non-type pattern.
  bool is_pack_ref(const TemplateArg& pattern, u16 depth, u16 i) {
    if (!head_.empty() && head_[0].depth == depth && i < head_.size()) return head_[i].pack != 0;
    if (pattern.kind == TemplateArgKind::value) return true;
    std::vector<QualType> found;
    pack_types_in(pattern.type, found);
    return std::ranges::any_of(found, [&](QualType q) { return types().rec(q).index == i; });
  }
  void pack_types_in(QualType t, std::vector<QualType>& out) {
    TypeRec r = types().rec(t);
    switch (r.kind) {
    case TypeKind::template_param:
      if (r.pack) out.push_back(t);
      return;
    case TypeKind::class_:
      for (const TemplateArg& a : flatten(w_->entities.rec(r.entity).args))
        if (a.kind == TemplateArgKind::type) pack_types_in(a.type, out);
      return;
    case TypeKind::dep_name:
    case TypeKind::deferred_alias:
      pack_types_in(r.inner, out);
      for (const TemplateArg& a : flatten(ins().seqs.elements(r.args)))
        if (a.kind == TemplateArgKind::type) pack_types_in(a.type, out);
      return;
    case TypeKind::array:
    case TypeKind::pointer:
    case TypeKind::reference:
    case TypeKind::transform:
    case TypeKind::pack_expansion: pack_types_in(r.inner, out); return;
    case TypeKind::member_pointer:
      pack_types_in(r.member_owner, out);
      pack_types_in(r.inner, out);
      return;
    case TypeKind::function:
      pack_types_in(r.inner, out);
      for (QualType p : r.params) pack_types_in(p, out);
      return;
    default: return;
    }
  }

public:
  // ------------------------------------------------------------ calls ([temp.deduct.call])

  // The template arguments of the function template `tmpl` for a call with `args`, after the
  // explicitly specified `explicit_args` ([temp.arg.explicit]); none when deduction fails
  // ([temp.deduct.general]).
  // `defaults` are its parameters' default arguments, by position ([dcl.fct.default]).
  // With `aggregate`, `tmpl` is an aggregate deduction candidate: its trailing pack takes its
  // length from the remaining arguments only if no other parameter deduces it
  // ([over.match.class.deduct]/5).
  std::optional<std::vector<TemplateArg>> deduce_call(const ast::DeclSema& tmpl, std::span<const ArgShape> args,
                                                       std::span<const TemplateArg> explicit_args,
                                                       std::span<const ast::NodeId> defaults = {},
                                                       CallDeductionFailure* failure = nullptr,
                                                       bool aggregate = false) {
    std::vector<ast::TemplateParamSema> params = w_->ins.seqs.elements(tmpl.template_params);
    if (params.empty()) return std::nullopt;
    Deducing deducing(this, params);
    u16 depth = params[0].depth;
    Deductions out(params.size());
    out.record_type_conflicts = failure != nullptr;
    if (!explicit_into(params, explicit_args, out.arguments)) return std::nullopt;
    TypeRec f = types().rec(tmpl.type);
    // A trailing function parameter pack takes the remaining arguments ([temp.deduct.call]/1); one
    // that is not trailing is not supported yet.
    const std::size_t n = f.params.size();
    const bool trailing = n > 0 && types().kind(f.params[n - 1]) == TypeKind::pack_expansion;
    const std::size_t fixed = trailing ? n - 1 : n;
    for (std::size_t i = 0; i < fixed; ++i)
      if (types().kind(f.params[i]) == TypeKind::pack_expansion) return std::nullopt;
    // Trailing parameters with default arguments need none ([temp.deduct.call]/1: only those with
    // an argument take part).
    // Before a trailing pack, the defaulted parameters just before it.
    std::size_t defaulted = 0;
    const std::size_t last = std::min(fixed, defaults.size());
    while (defaulted < last && defaults[last - 1 - defaulted] != ast::NodeId::none) ++defaulted;
    const std::size_t least = fixed - defaulted;  // with no pack, `fixed` is every parameter
    if (args.size() < least || (args.size() > n && !trailing && !f.variadic)) {
      if (failure)
        *failure = args.size() < least ? CallDeductionFailure{CallDeductionFailure::Kind::too_few, least}
                                       : CallDeductionFailure{CallDeductionFailure::Kind::too_many, n};
      return std::nullopt;
    }
    // The explicitly specified arguments are substituted first ([temp.deduct.general]/2); packs
    // stay open, to be extended by deduction ([temp.arg.explicit]/9).
    Bindings given = bindings(depth, out.arguments);
    for (auto& a : given.levels[depth])
      if (a && a->kind == TemplateArgKind::pack) a = std::nullopt;
    auto valid_return = [&] {
      auto ret = substitute(f.inner, given);
      return ret && !types().is_array(*ret) && !types().is_function(*ret);
    };
    std::vector<QualType> explicit_parameters;
    std::optional<QualType> explicit_pack_pattern;
    if (!explicit_args.empty()) {
      // Substitute in written order before deduction can fail ([temp.deduct.general]).
      if (!tmpl.has_trailing_return && !valid_return()) return std::nullopt;
      for (std::size_t i = 0; i < fixed; ++i) {
        auto p = substitute(f.params[i], given);
        if (!p || types().is_void(*p) || types().is_cvref_function(*p)) return std::nullopt;
        explicit_parameters.push_back(*p);
      }
      if (trailing) {
        explicit_pack_pattern = substitute(types().rec(f.params[n - 1]).inner, given);
        if (!explicit_pack_pattern) return std::nullopt;
      }
      if (tmpl.has_trailing_return && !valid_return()) return std::nullopt;
    }
    const auto argument_failure = [&](std::size_t i) -> std::nullopt_t {
      if (failure) {
        const auto kind = out.type_conflict ? CallDeductionFailure::Kind::conflicting_types
                                            : CallDeductionFailure::Kind::argument;
        *failure = {kind, i, out.type_conflict};
      }
      return std::nullopt;
    };
    for (std::size_t i = 0; i < fixed && i < args.size(); ++i) {
      out.type_conflict.reset();
      if (!args[i].deducible && args[i].overloads.empty() && args[i].elements.empty()) continue;
      auto p0 = explicit_args.empty() ? substitute(f.params[i], given)
                                      : std::optional{explicit_parameters[i]};
      if (!p0) return std::nullopt;
      if (!mentions(*p0, depth)) continue;  // checked by overload resolution as a conversion
      if (args[i].list) {
        // [temp.deduct.call]/1: a braced list deduces P' of std::initializer_list<P'> or of
        // P'[N] from each element, and a constant parameter N from a non-empty list's length;
        // for any other P it is a non-deduced context.
        if (const auto array = array_list_pattern(*p0); array && !args[i].elements.empty()) {
          const TypeRec r = types().rec(*array);
          for (const ArgShape& e : args[i].elements)
            if (e.deducible && mentions(r.inner, depth) && !deduce_fixed_call_argument(r.inner, e, depth, out))
              return argument_failure(i);
          if (r.bound_value != ConstId::none && ins().values.is<ast::VDepParam>(r.bound_value)) {
            const auto n = ins().values.get<ast::VDepParam>(r.bound_value);
            const QualType size = types().canonical(types().builtin(w_->target.size_type));
            const ConstId length = w_->values.integer(size, args[i].elements.size());
            if (n.depth == depth && !deduce_array_bound(out, depth, n.index, value_arg(size, length)))
              return argument_failure(i);
          }
          continue;
        }
        const auto element = initializer_list_pattern(*p0);
        if (!element || !mentions(*element, depth)) continue;
        for (const ArgShape& e : args[i].elements)
          if (e.deducible && !deduce_fixed_call_argument(*element, e, depth, out)) return argument_failure(i);
        continue;
      }
      if (!args[i].overloads.empty()) {
        if (!deduce_overload_argument(*p0, args[i], depth, out)) return argument_failure(i);
        continue;
      }
      if (!deduce_fixed_call_argument(*p0, args[i], depth, out)) return argument_failure(i);
    }
    if (trailing) {
      auto p0 = explicit_args.empty() ? substitute(types().rec(f.params[n - 1]).inner, given)
                                      : explicit_pack_pattern;
      if (!p0) return std::nullopt;
      // The elements given explicitly take the first remaining arguments.
      std::size_t skip = 0;
      for (auto [d, k] : own_packs(type_arg(*p0)))
        if (d == depth && explicit_packs_.contains(k)) skip = std::max<std::size_t>(skip, ins().seqs.size(out.arguments[k]->elems));
      std::vector<TemplateArg> as;
      QualType p = *p0;
      Allowance allow;
      // The aggregate candidate's pack already deduced from an earlier parameter: each remaining
      // argument deduces its element, and an element without a deducible argument is the one
      // deduced, so that it agrees.
      std::optional<std::size_t> known;
      std::vector<std::pair<u16, u16>> refs;
      if (aggregate) refs = own_packs(type_arg(*p0));
      for (auto [d, k] : refs)
        if (d == depth && k < out.arguments.size() && out.arguments[k] &&
            out.arguments[k]->kind == TemplateArgKind::pack)
          known = ins().seqs.size(out.arguments[k]->elems);
      if (known) {
        const CallPair pattern = call_pair(*p0, ArgShape{*p0}, depth);
        p = pattern.p;
        allow = pattern.allow;
        const Bindings deduced = bindings(depth, out.arguments);
        const std::size_t remaining = args.size() > fixed ? args.size() - fixed : 0;
        for (std::size_t j = 0; j < std::max(*known, remaining); ++j) {
          if (j < remaining && args[fixed + j].deducible) {
            as.push_back(type_arg(call_pair(*p0, args[fixed + j], depth).a));
            continue;
          }
          if (j >= *known) return argument_failure(fixed + j);
          auto e = substitute(p, element(deduced, j, refs));
          if (!e) return std::nullopt;
          as.push_back(type_arg(*e));
        }
      } else {
        for (std::size_t i = fixed; i < args.size(); ++i) {
          if (i - fixed >= skip && !args[i].deducible) return argument_failure(i);
          auto [pi, a, al] = call_pair(*p0, args[i], depth);
          p = pi;
          allow = al;
          as.push_back(type_arg(a));
        }
      }
      out.type_conflict.reset();
      std::optional<std::size_t> element;
      if (!deduce_expansion(type_arg(p), as, depth, out, allow, failure ? &element : nullptr)) {
        if (element) return argument_failure(fixed + *element);
        return std::nullopt;
      }
    }
    return finish_deduction(tmpl, params, std::move(out));
  }
  // The template arguments of conversion function template `tmpl` for a conversion to `a`, the
  // type the conversion requires ([temp.deduct.conv]); none when deduction fails.
  std::optional<std::vector<TemplateArg>> deduce_conversion(const ast::DeclSema& tmpl, QualType a) {
    std::vector<ast::TemplateParamSema> params = w_->ins.seqs.elements(tmpl.template_params);
    if (params.empty()) return std::nullopt;
    Deducing deducing(this, params);
    const u16 depth = params[0].depth;
    Deductions out(params.size());
    // P is the conversion function template's return type (/1); a reference P deduces from the
    // type it refers to (/4).
    QualType p = types().rec(tmpl.type).inner;
    if (types().is_reference(p)) p = types().rec(p).inner;
    // /3: A's top-level cv-qualifiers are ignored, and a reference A is the type it refers to.
    const bool reference_a = types().is_reference(a);
    if (reference_a) a = types().rec(a).inner;
    Allowance allow;
    if (reference_a) {
      allow.more_cv = true;  // /5.1: A can be more cv-qualified than the deduced A
    } else {
      // /4: P's array or function type decays, and its top-level cv-qualifiers are ignored.
      if (types().is_array(p)) p = types().pointer(types().rec(p).inner);
      else if (types().is_function(p)) p = types().pointer(p);
      p = Types::unqualified(types().canonical(p));
      a = Types::unqualified(types().canonical(a));
      // /5.2, /5.3: a qualification or function pointer conversion can reach A.
      allow.qualification = types().is_pointer(p);
      allow.function_conversion = types().is_pointer(p) && types().is_function(types().pointee(p));
    }
    if (mentions(p, depth) && !deduce(p, a, depth, out, allow)) return std::nullopt;
    return finish_deduction(tmpl, params, std::move(out));
  }
  // The deduced arguments of `tmpl` completed: a deduced value converted to its parameter's type,
  // the rest from defaults ([temp.deduct.general]).
  std::optional<std::vector<TemplateArg>> finish_deduction(const ast::DeclSema& tmpl,
                                                           std::span<const ast::TemplateParamSema> params,
                                                           Deductions deduced) {
    if (!merge_array_bounds(deduced, params)) return std::nullopt;
    auto& out = deduced.arguments;
    const u16 depth = params[0].depth;
    // A value deduced from an array bound converts to its parameter's type
    // ([temp.deduct.type]/20).
    for (std::size_t i = 0; i < params.size(); ++i) {
      if (!out[i] || params[i].kind != TemplateArgKind::value || params[i].pack) continue;
      if (params[i].placeholder != ast::Placeholder::none) {  // the deduced value's own type
        auto v = placeholder_value(*out[i], params[i].placeholder);
        if (!v) return std::nullopt;
        out[i] = *v;
        continue;
      }
      auto pt = substitute(params[i].type, bindings(depth, out));
      if (pt && types().is_class(*pt) && types().is_dependent(params[i].type)) return std::nullopt;
      auto v = pt ? converted_value(*out[i], *pt) : std::nullopt;
      if (!v) return std::nullopt;
      out[i] = *v;
    }
    return complete(tmpl, params, std::move(out));
  }
  // A call argument's P/A pair, adjusted as [temp.deduct.call]/2–4 say: a forwarding reference
  // from an lvalue deduces an lvalue reference; otherwise A decays and loses its top-level cv.
  struct CallPair {
    QualType p;
    QualType a;
    Allowance allow;
  };
  CallPair call_pair(QualType p, const ArgShape& arg, u16 depth) {
    QualType a = arg.type;
    Allowance allow;
    if (types().is_reference(p)) {
      TypeRec pr = types().rec(p);
      TypeRec inner = types().rec(pr.inner);
      if (pr.rvalue_ref && inner.kind == TypeKind::template_param && inner.depth == depth &&
          Types::cv(types().canonical(pr.inner)) == Cv::none && arg.lvalue)
        a = types().lvalue_ref(a);
      p = pr.inner;
      allow.more_cv = true;
      allow.function_conversion = types().is_function(p);
    } else {
      if (types().is_array(a)) a = types().pointer(types().rec(a).inner);
      else if (types().is_function(a)) a = types().pointer(a);
      else a = Types::unqualified(types().canonical(a));
      p = Types::unqualified(types().canonical(p));
      allow.qualification = types().is_pointer(p);
      allow.function_conversion = types().is_pointer(p) && types().is_function(types().pointee(p));
    }
    return {p, a, allow};
  }
  // The array type P'[N] when `p`, without its reference, is one ([temp.deduct.call]/1).
  std::optional<QualType> array_list_pattern(QualType p) {
    if (types().is_reference(p)) p = types().rec(p).inner;
    p = types().canonical(p);
    if (types().kind(p) != TypeKind::array) return std::nullopt;
    return p;
  }
  // P' when `p`, without its reference and cv-qualifiers, is std::initializer_list<P'>
  // ([temp.deduct.call]/1).
  std::optional<QualType> initializer_list_pattern(QualType p) {
    if (types().is_reference(p)) p = types().rec(p).inner;
    p = types().canonical(p);
    if (!types().is_class(p)) return std::nullopt;
    const EntityRec& specialization = w_->entities.rec(types().class_of(p));
    if (specialization.templ == EntityId::none || specialization.args.size() != 1 ||
        specialization.args[0].kind != TemplateArgKind::type)
      return std::nullopt;
    const EntityRec& primary = w_->entities.rec(specialization.templ);
    if (primary.name != ins().names.intern("initializer_list") || primary.scope == EntityId::none)
      return std::nullopt;
    const EntityRec& ns = w_->entities.rec(primary.scope);
    if (ns.kind != EntityKind::namespace_ || ns.scope != EntityId::none || ns.name != ins().names.intern("std"))
      return std::nullopt;
    return specialization.args[0].type;
  }
  // [temp.deduct.call]/4.3, /5: a fixed class reference or pointer parameter can deduce
  // from a base when its adjusted argument type does not match directly.
  bool deduce_fixed_call_argument(QualType param, const ArgShape& arg, u16 depth,
                                  Deductions& out) {
    const auto [p, a, allow] = call_pair(param, arg, depth);
    const bool pointer = allow.qualification && types().is_pointer(a);
    const QualType pattern = pointer ? types().pointee(p) : p;
    const QualType actual = pointer ? types().pointee(a) : a;
    if ((!pointer && !allow.more_cv) || !class_definition || !types().is_class(pattern) ||
        !types().is_class(actual) || types().is_dependent(actual))
      return deduce(p, a, depth, out, allow);
    const EntityId templ = w_->entities.rec(types().class_of(pattern)).templ;
    if (templ == EntityId::none) return deduce(p, a, depth, out, allow);

    // Leave deduction through a referenced pack or template template parameter to its
    // existing path. Explicit non-pack arguments have already been substituted into P.
    std::vector<std::pair<u16, u16>> refs;
    params_in(pattern, refs);
    if (std::ranges::any_of(refs, [&](auto ref) {
          auto [d, i] = ref;
          return d == depth && i < head_.size() &&
                 (head_[i].pack || head_[i].kind == TemplateArgKind::template_);
        }))
      return deduce(p, a, depth, out, allow);

    // Each P/A pair deduces independently ([temp.deduct.type]/2). A match must agree with
    // other arguments, but a disagreement cannot make a different base match.
    std::optional<CallDeductionFailure::TypeConflict> direct_conflict;
    auto matches = [&](QualType candidate, bool direct = false) {
      Deductions trial(out.arguments.size());
      trial.record_type_conflicts = direct && out.record_type_conflicts;
      const bool matched = deduce(p, candidate, depth, trial, allow) && merge_array_bounds(trial, head_);
      if (trial.record_type_conflicts && !matched) direct_conflict = trial.type_conflict;
      return matched;
    };
    if (matches(a, true)) return deduce(p, a, depth, out, allow);

    const Cv class_cv = Types::cv(types().canonical(actual));
    const Cv pointer_cv = Types::cv(types().canonical(a));
    auto base_argument = [&](EntityId cls) {
      QualType base = types().add_cv(types().class_type(cls), class_cv);
      return pointer ? types().add_cv(types().pointer(base), pointer_cv) : base;
    };
    const EntityId root = types().class_of(actual);
    std::map<EntityId, std::vector<EntityId>> bases;
    std::vector<EntityId> matching;
    std::vector<EntityId> pending{root};
    while (!pending.empty()) {
      const EntityId cls = pending.back();
      pending.pop_back();
      auto [it, inserted] = bases.try_emplace(cls);
      if (!inserted) continue;
      // Snapshot the edges before asking for any other class definition. Access and the
      // number of subobjects of each type are conversion checks.
      if (const ClassRec* rec = class_definition(cls))
        for (const BaseRec& base : rec->bases) it->second.push_back(base.cls);
      pending.append_range(it->second);
      if (cls != root && w_->entities.rec(cls).templ == templ && matches(base_argument(cls)))
        matching.push_back(cls);
    }

    // A match is discarded if it is a proper base of any other match, regardless of
    // the paths from the argument to either base ([temp.deduct.call]/5).
    for (EntityId cls : matching) pending.append_range(bases.at(cls));
    std::set<EntityId> dominated;
    while (!pending.empty()) {
      const EntityId cls = pending.back();
      pending.pop_back();
      if (dominated.insert(cls).second) pending.append_range(bases.at(cls));
    }
    std::erase_if(matching, [&](EntityId cls) { return dominated.contains(cls); });
    if (matching.empty() && direct_conflict) out.type_conflict = direct_conflict;
    return matching.size() == 1 && deduce(p, base_argument(matching.front()), depth, out, allow);
  }
  // [temp.deduct.call]/6: try each non-template overload independently. Deduction from other
  // parameters cannot disambiguate these trials, but it must agree with a unique result.
  bool deduce_overload_argument(QualType param, const ArgShape& arg, u16 depth,
                                Deductions& out) {
    QualType base = types().referee(param);
    if (types().is_pointer(base)) base = types().pointee(base);
    if (!types().is_function(base)) return true;
    std::optional<CallPair> chosen;
    const auto saved = explicit_packs_;
    for (QualType t : arg.overloads) {
      CallPair pair = call_pair(param, {t, arg.lvalue}, depth);
      Deductions trial(out.arguments.size());
      const bool matched = deduce(pair.p, pair.a, depth, trial, pair.allow) && merge_array_bounds(trial, head_);
      explicit_packs_ = saved;
      if (!matched) continue;
      if (chosen && types().canonical(chosen->a) != types().canonical(pair.a)) return true;
      chosen = pair;
    }
    return !chosen || deduce(chosen->p, chosen->a, depth, out, chosen->allow);
  }
  // Explicitly specified template arguments, by parameter ([temp.arg.explicit]): one each, and a
  // pack takes the rest; a value converted to its parameter's type with the arguments before it
  // substituted ([temp.arg.nontype]/1, [temp.deduct.general]/2). False if they do not fit.
  // When checking a replayable variable initializer, a value with no constant is checked for
  // kind and type but left unbound. The caller does not complete or use these bindings as a key.
  bool explicit_into(std::span<const ast::TemplateParamSema> params, std::span<const TemplateArg> written,
                     std::vector<std::optional<TemplateArg>>& out, bool defer_values = false,
                     std::optional<TemplateArgumentFailure>* failure = nullptr) {
    using Reason = TemplateArgumentFailure::Reason;
    u16 depth = params.empty() ? 0 : params[0].depth;
    auto deferred = [defer_values](const TemplateArg& a) {
      return defer_values && a.kind == TemplateArgKind::value && a.value == ConstId::none && a.elems.index == 0;
    };
    auto reject = [&](Reason reason, std::size_t argument, std::size_t parameter,
                      std::optional<QualType> target = std::nullopt) -> std::optional<TemplateArg> {
      if (failure) *failure = TemplateArgumentFailure{reason, argument, parameter, target};
      return std::nullopt;
    };
    auto one = [&](std::size_t i, std::size_t j) -> std::optional<TemplateArg> {
      const auto& p = params[i];
      auto a = written[j];
      // The injected-class-name names the class for a type parameter, the template for a template
      // template parameter ([temp.local]/1).
      if (a.kind == TemplateArgKind::template_ && p.kind == TemplateArgKind::type && a.templ != EntityId::none &&
          types().is_class(a.type))
        a = type_arg(a.type);
      if (a.kind != p.kind) return reject(Reason::kind, j, i);
      if (p.kind == TemplateArgKind::type) return a;
      if (p.kind == TemplateArgKind::template_) {
        std::optional<TemplateHeadMismatch> mismatch;
        if (template_matches(p, a, failure ? &mismatch : nullptr)) return a;
        if (failure) *failure = TemplateArgumentFailure{Reason::template_head, j, i, std::nullopt, mismatch};
        return std::nullopt;
      }
      if (p.placeholder != ast::Placeholder::none) {
        if (deferred(a))
          return types().is_integral(a.type) || types().is_dependent(a.type) ? std::optional(a) : reject(Reason::value, j, i);
        const auto placed = placeholder_value(a, p.placeholder);
        return placed ? placed : reject(Reason::value, j, i);
      }
      auto pt = substitute(p.type, bindings(depth, out));
      if (!pt || (types().is_class(*pt) && types().is_dependent(p.type))) return reject(Reason::value, j, i);
      if (deferred(a))
        return types().is_integral(*pt) || types().is_dependent(*pt) ? std::optional(a) : reject(Reason::value, j, i);
      const auto converted = converted_value(a, *pt);
      return converted ? converted : reject(Reason::conversion, j, i, *pt);
    };
    std::size_t j = 0;
    for (std::size_t i = 0; i < params.size() && j < written.size(); ++i) {
      if (params[i].pack) {
        std::vector<TemplateArg> es;
        bool deferred_pack = false;
        for (; j < written.size(); ++j) {
          auto v = one(i, j);
          if (!v) return false;
          if (deferred(*v)) deferred_pack = true;
          else es.push_back(*v);
        }
        if (!deferred_pack) {
          out[i] = pack(es);
          explicit_packs_.insert(u16(i));
        }
        break;
      }
      auto v = one(i, j++);
      if (!v) return false;
      if (!deferred(*v)) out[i] = *v;
    }
    if (j == written.size()) return true;
    reject(Reason::extra, j, params.size());
    return false;
  }

  // Whether template `a`'s template-head is equivalent to template template parameter `p`'s:
  // parameters of the same kinds and packs, values of the same types position by position, nested
  // heads alike ([temp.over.link]/6).
  bool heads_equivalent(const ast::TemplateParamSema& p, EntityId a) {
    if (!template_decl) return false;
    auto d = template_decl(a);
    if (!d) return false;
    return heads_equivalent(ins().seqs.elements(p.params), ins().seqs.elements(d->template_params));
  }
  bool heads_equivalent(std::span<const ast::TemplateParamSema> ps, std::span<const ast::TemplateParamSema> as) {
    if (ps.size() != as.size()) return false;
    if (ps.empty()) return true;
    Bindings b = Bindings::of(as[0].depth, own_args(ps));
    for (std::size_t i = 0; i < ps.size(); ++i) {
      if (ps[i].kind != as[i].kind || ps[i].pack != as[i].pack || ps[i].placeholder != as[i].placeholder ||
          ps[i].concept_template != as[i].concept_template)
        return false;
      // Two placeholder parameters are equivalent; their types are their own positions.
      if (ps[i].kind == TemplateArgKind::value && ps[i].placeholder == ast::Placeholder::none) {
        auto t = substitute(as[i].type, b);
        if (!t || types().canonical(*t) != types().canonical(ps[i].type)) return false;
      }
      if (ps[i].kind == TemplateArgKind::template_ &&
          !heads_equivalent(ins().seqs.elements(ps[i].params), ins().seqs.elements(as[i].params)))
        return false;
    }
    return true;
  }

  // GCC uses the target's identity for an unconstrained alias that forwards its complete
  // parameter list unchanged. An alias with different defaults still denotes its own template.
  EntityId template_argument_entity(const ast::DeclSema& decl) {
    if (compatibility != ast::Compatibility::gcc || decl.kind != ast::DeclKind::type_alias ||
        decl.constraints != ConstId::none || !types().is_class(decl.type) || !template_decl)
      return decl.entity;
    const EntityRec& result = w_->entities.rec(types().class_of(decl.type));
    if (result.templ == EntityId::none) return decl.entity;
    const auto target = template_decl(result.templ);
    if (!target || target->kind != ast::DeclKind::class_) return decl.entity;
    const auto params = ins().seqs.elements(decl.template_params);
    const auto target_params = ins().seqs.elements(target->template_params);
    if (target_params.empty() || !heads_equivalent(params, target_params)) return decl.entity;
    const auto own = own_args(params);
    if (result.args != own) return decl.entity;
    const auto renamed = Bindings::of(target_params[0].depth, own);
    for (std::size_t i = 0; i < params.size(); ++i) {
      const auto& source = params[i];
      const auto& target = target_params[i];
      if (source.has_default != target.has_default) return decl.entity;
      if (source.has_default && source.default_ != target.default_) {
        const auto target_default = substitute_arg(target.default_, renamed, /*default_argument=*/true);
        if (!target_default || *target_default != source.default_) return decl.entity;
      }
    }
    return result.templ;
  }

  // The type template `templ` names with `args`, as a template-id says it ([temp.names]): a class
  // template's specialization, an alias template's type with the arguments substituted
  // ([temp.alias]/2); none when the arguments do not fit ([temp.deduct.general]/8).
  std::optional<QualType> apply_template(EntityId templ, std::span<const TemplateArg> written,
                                         AliasSubstitution use = AliasSubstitution::ordinary) {
    if (!template_decl) return std::nullopt;
    std::vector<TemplateArg> args = flatten(written);  // `TT<args>` keeps its own head's packs
    auto decl = template_decl(templ);
    if (!decl) return std::nullopt;
    std::vector<ast::TemplateParamSema> ps = ins().seqs.elements(decl->template_params);
    if (misplaced_expansion(ps, args)) {
      // A class template's arguments wait for the expansion (#2577); an alias's are not supported
      // yet (#210).
      if (decl->kind != ast::DeclKind::class_ || !expansion_prefix_fits(ps, args)) return std::nullopt;
      return types().class_type(specialize_class(templ, args));
    }
    std::vector<std::optional<TemplateArg>> out(ps.size());
    std::set<u16> saved = std::exchange(explicit_packs_, {});
    bool fits = explicit_into(ps, args, out);
    explicit_packs_ = std::move(saved);
    if (!fits) return std::nullopt;
    auto full = complete(*decl, ps, out);
    if (!full) return std::nullopt;
    if (decl->kind == ast::DeclKind::type_alias) {
      auto bindings = Bindings::of(ps.empty() ? 0 : ps[0].depth, *full);
      if (alias_type) return alias_type(*decl, *full, bindings, use);
      return substitute(decl->type, bindings);
    }
    return types().class_type(specialize_class(templ, *full));
  }

  // Whether template `a` is an argument template template parameter `p` takes ([temp.arg.template]/4,
  // P0522): p's own parameters, made unique, are arguments a's head takes, with a's defaults. A
  // template template parameter (dependent) is checked when it is bound.
  bool template_matches(const ast::TemplateParamSema& p, const TemplateArg& a,
                        std::optional<TemplateHeadMismatch>* mismatch) {
    if (p.concept_template != a.concept_template) return false;
    if (a.templ == EntityId::none) return true;
    if (!template_decl) return false;
    auto decl = template_decl(a.templ);
    if (!decl) return false;
    std::vector<ast::TemplateParamSema> ps = ins().seqs.elements(p.params);
    if (decl->constraints != ConstId::none && compatibility == ast::Compatibility::clang &&
        (p.type_constraint != ConstId::none || std::ranges::any_of(ps, [&](const ast::TemplateParamSema& inner) {
          return ins().values.is<ast::VConceptParameter>(inner.type_constraint);
        }))) return false;
    std::vector<ast::TemplateParamSema> as = ins().seqs.elements(decl->template_params);
    std::vector<TemplateArg> synth;
    if (!ps.empty()) {
      auto u = substitute_args(own_args(ps), unique_bindings(ps));
      if (!u) return false;
      synth = flatten(*u);
    }
    // A trailing pack of p's stands for any number of arguments of its kind
    // ([temp.arg.template]/3's example: `template<class...> class` takes `template<class, class>`):
    // a unique one for each of a's remaining parameters, an expansion for a's own pack.
    if (!ps.empty() && ps.back().pack && !synth.empty() && is_expansion(synth.back())) {
      TemplateArg pack = synth.back();
      synth.pop_back();
      for (std::size_t j = synth.size(); j < as.size(); ++j) {
        if (as[j].kind != ps.back().kind) {
          if (mismatch) *mismatch = TemplateHeadMismatch{j, ps.back().kind, as[j].kind};
          return false;
        }
        if (as[j].pack) {
          synth.push_back(pack);
          break;
        }
        u16 index = u16(ps.size() + j);  // past p's own unique parameters
        if (as[j].kind == TemplateArgKind::type) synth.push_back(type_arg(types().template_param(unique_depth, index)));
        else if (as[j].kind == TemplateArgKind::value)
          synth.push_back(value_arg(as[j].type, ins().intern_value(ast::VDepParam{unique_depth, index})));
        else synth.push_back({TemplateArgKind::template_, types().template_param(unique_depth, index), ConstId::none, {},
                              EntityId::none, as[j].concept_template});
      }
    }
    std::vector<std::optional<TemplateArg>> out(as.size());
    std::set<u16> saved = std::exchange(explicit_packs_, {});
    std::optional<TemplateArgumentFailure> failure;
    auto* evidence = mismatch ? &failure : nullptr;
    const bool ok = explicit_into(as, synth, out, false, evidence) &&
                    complete(*decl, as, std::move(out), evidence).has_value();
    explicit_packs_ = std::move(saved);
    if (failure) {
      const auto argument = failure->argument;
      const auto parameter = failure->parameter;
      using Reason = TemplateArgumentFailure::Reason;
      switch (failure->reason) {
        case Reason::extra: *mismatch = TemplateHeadMismatch{argument, synth[argument].kind, std::nullopt}; break;
        case Reason::missing: *mismatch = TemplateHeadMismatch{parameter, std::nullopt, as[parameter].kind}; break;
        case Reason::kind: *mismatch = TemplateHeadMismatch{parameter, synth[argument].kind, as[parameter].kind}; break;
        default: break;
      }
    }
    return ok;
  }

  // The argument of a non-type parameter declared with a placeholder: the parameter's type is
  // deduced from the argument ([temp.arg.nontype]/1, [dcl.type.auto.deduct]), here the argument's
  // own type without cv, and must be structural ([temp.param]/7). Template-argument identity
  // then includes that type ([temp.type]): `1` and `1u` are different arguments.
  // `decltype(auto)` deduces the same, which is right for a prvalue or a name of a non-reference
  // object, but not for a parenthesized lvalue or a reference, whose declared type and value
  // category the argument no longer has (#1401).
  std::optional<TemplateArg> placeholder_value(const TemplateArg& a, ast::Placeholder placeholder = ast::Placeholder::auto_) {
    if (a.kind != TemplateArgKind::value) return std::nullopt;
    if (ast::lvalue_placeholder(placeholder)) {
      const QualType source = types().canonical(reference_alternative(a).type);
      if (!types().is_reference(source) || types().rec(source).rvalue_ref) return std::nullopt;
      auto target = types().referee(source);
      if (placeholder == ast::Placeholder::const_lvalue_auto) target = types().add_cv(target, ast::Cv::const_);
      return converted_value(a, types().lvalue_ref(target));
    }
    if (a.value == ConstId::none) return std::nullopt;
    const QualType t = types().canonical(Types::unqualified(a.type));
    if (types().is_dependent(t)) return TemplateArg{TemplateArgKind::value, t, a.value};
    if (!types().is_integral(t) && !types().is_enum(t) && !types().is_pointer(t) && !types().is_member_pointer(t) &&
        !types().is(t, Builtin::nullptr_t) && !types().is_class(t))
      return std::nullopt;
    return converted_value(TemplateArg{TemplateArgKind::value, t, a.value}, t);
  }

  // A template argument's value as a converted constant expression of type `t` ([expr.const]):
  // an integral conversion that is not narrowing, or a null pointer of type std::nullptr_t to a
  // pointer. None when it does not convert.
  std::optional<TemplateArg> converted_value(const TemplateArg& a, QualType t) {
    t = types().canonical(Types::unqualified(t));
    if (types().is_reference(t) && !types().rec(t).rvalue_ref) {
      const auto reference = reference_alternative(a);
      const QualType source = types().canonical(reference.type);
      const ConstId address = reference.value;
      if (!types().is_reference(source) || types().rec(source).rvalue_ref) return std::nullopt;
      if (ins().values.is_dependent(address)) return value_arg(t, address);
      if (!ins().values.is<ast::VLvalue>(address)) return std::nullopt;
      const auto target = ins().values.get<ast::VLvalue>(address);
      if (target.offset || ins().seqs.size(target.path) || !ins().values.is<ast::VEntity>(target.base)) return std::nullopt;
      const QualType from = types().referee(source), to = types().referee(t);
      if (Types::unqualified(from) != Types::unqualified(to) ||
          (std::to_underlying(Types::cv(from)) & std::to_underlying(Types::cv(to))) != std::to_underlying(Types::cv(from)))
        return std::nullopt;
      return value_arg(t, address);
    }
    // A class argument for a parameter of another type converts by its conversion function
    // ([temp.arg.nontype]/1, [expr.const]/12), whose value the parser recorded.
    if (types().is_class(a.type) && !types().is_class(t) && !types().is_dependent(t) && a.kind == TemplateArgKind::value &&
        ins().seqs.size(a.elems) > 1)
      return converted_value(ins().seqs.at(a.elems, 1), t);
    if (a.value == ConstId::none || types().is_reference(a.type)) return std::nullopt;
    if (needs_class_value_check(a.type, t, a.value)) {
      if (!structural_class_parameter(t)) return std::nullopt;
      if (ins().values.is<ast::VDepCall>(a.value)) {
        const auto result = ins().values.get<ast::VDepCall>(a.value).result_type;
        // The expression is still value-dependent. The call retains its own nominal
        // result type for the conversion when an alias use demands the argument.
        return types().is_class(result) ? std::optional(value_arg(t, a.value)) : std::nullopt;
      }
      if (types().canonical(Types::unqualified(a.type)) != t) return std::nullopt;
      // A direct reference to another class parameter retains its known type until substitution.
      if (ins().values.is<ast::VDepParam>(a.value) &&
          ins().values.get<ast::VDepParam>(a.value).depth != dependent_depth)
        return value_arg(t, a.value);
      if (!ins().values.is<ast::VAggregate>(a.value)) return std::nullopt;
      const auto& aggregate = ins().values.get<ast::VAggregate>(a.value);
      const auto values = ins().seqs.elements(aggregate.elems);
      const auto& fields = classes_->find(types().class_of(t))->fields;
      if (aggregate.type != t || values.size() != fields.size()) return std::nullopt;
      // Normalize to the declared field types so the value is independent of how it was formed.
      std::vector<ConstId> canonical;
      canonical.reserve(fields.size());
      for (std::size_t i = 0; i < fields.size(); ++i) {
        if (!ins().values.is<ast::VInt>(values[i])) return std::nullopt;
        canonical.push_back(w_->values.integer(fields[i].type, ast::int_bits(ins(), values[i])));
      }
      return value_arg(t, w_->values.aggregate(t, canonical));
    }
    // A value-dependent conditional whose alternatives are enumerators of the parameter's own
    // enumeration has that type ([temp.arg.nontype]/2, [expr.cond]/7, #1781).
    const bool same_enum_conditional = ins().values.is<ast::VDepConditional>(a.value) && types().is_enum(t) &&
                                       types().canonical(ins().values.get<ast::VDepConditional>(a.value).type) == t;
    if (is_projection(a.value) && !types().is_dependent(t) && !types().is_integral(t) && !same_enum_conditional)
      return std::nullopt;
    // Predicate conversions to non-bool destinations need a dependent conversion (#209).
    // Dependent size queries convert once the concrete value is known.
    ConstId pattern = is_expansion(a) ? pattern_of(a).value : a.value;
    if (ins().values.is<ast::VDepOp>(pattern)) {
      if (ast::returns_size_type(ins().values.get<ast::VDepOp>(pattern).op)) {
        if (!types().is_dependent(t) && !types().is_integral(t)) return std::nullopt;
      } else if (ast::is_predicate(ins().values.get<ast::VDepOp>(pattern).op) && !types().is(t, Builtin::bool_)) {
        return std::nullopt;
      }
    }
    if (types().is_dependent(t) || ins().values.is_dependent(a.value)) return TemplateArg{TemplateArgKind::value, t, a.value};
    if (types().is_integral(t) && ins().values.is<ast::VInt>(a.value)) {
      // An unscoped enumeration converts through its underlying type ([conv.prom]); a scoped one
      // does not convert ([dcl.enum]).
      QualType from = a.type;
      if (types().is_enum(from)) {
        const EnumRec* e = classes_->find_enum(types().enum_of(types().canonical(from)));
        if (!e || e->scoped || !e->underlying) return std::nullopt;
        from = *e->underlying;
      }
      ConstId value = ast::convert_integral(ins(), w_->target, a.value, from);
      ConstId c = ast::convert_integral(ins(), w_->target, value, t);
      ConstId back = ast::convert_integral(ins(), w_->target, c, from);
      auto neg = [&](ConstId v, QualType of) {
        return ast::is_signed(w_->target, *types().builtin_of(of)) && ast::is_negative(ast::int_bits(ins(), v));
      };
      if (back != value || neg(c, t) != neg(value, from)) return std::nullopt;  // narrowing ([dcl.init.list]/7)
      return TemplateArg{TemplateArgKind::value, t, c};
    }
    if (types().is_pointer(t) && ins().values.is<ast::VNullptr>(a.value)) return TemplateArg{TemplateArgKind::value, t, a.value};
    if (types().canonical(a.type) == t) return TemplateArg{TemplateArgKind::value, t, a.value};
    return std::nullopt;
  }

  // Whether `args`, packs' elements in place, have a pack expansion for a parameter that is not
  // a pack. [temp.arg.general]/4 allows it: the arguments match the parameters once the
  // expansion is substituted. A class template's specialization keeps them as written meanwhile,
  // its arguments not matched to its parameters (#2577); substitution matches them
  // (`apply_template`). Matched arguments never have an expansion of their own: a pack
  // parameter's is a pack.
  bool misplaced_expansion(std::span<const ast::TemplateParamSema> params, std::span<const TemplateArg> args) {
    for (std::size_t i = 0; i < args.size() && i < params.size() && !params[i].pack; ++i)
      if (is_expansion(args[i])) return true;
    return false;
  }
  bool unmatched_arguments(std::span<const TemplateArg> args) {
    return std::ranges::any_of(args, [&](const TemplateArg& a) { return is_expansion(a); });
  }
  // The arguments before the first expansion have their parameters' kinds.
  bool expansion_prefix_fits(std::span<const ast::TemplateParamSema> params, std::span<const TemplateArg> args) {
    for (std::size_t i = 0; i < args.size() && !is_expansion(args[i]); ++i) {
      if (i >= params.size()) return false;
      if (params[i].pack) return std::ranges::all_of(args.subspan(i), [&](const TemplateArg& a) { return a.kind == params[i].kind; });
      if (args[i].kind != params[i].kind) return false;
    }
    return true;
  }

  // Default template arguments for what deduction left ([temp.deduct.general]/5), then every
  // parameter must have an argument.
  std::optional<std::vector<TemplateArg>> complete(const ast::DeclSema& tmpl, std::span<const ast::TemplateParamSema> params,
                                                    std::vector<std::optional<TemplateArg>> out,
                                                    std::optional<TemplateArgumentFailure>* failure = nullptr) {
    if (params.empty()) return std::vector<TemplateArg>{};
    u16 depth = params[0].depth;
    for (std::size_t i = 0; i < params.size(); ++i) {
      // A class-valued parameter's declared type is fixed in this profile. Check before
      // accepting a deduced argument or any form of omitted default ([temp.arg.nontype]).
      if (params[i].kind == TemplateArgKind::value && params[i].placeholder == ast::Placeholder::none &&
          types().is_dependent(params[i].type)) {
        auto type = substitute(params[i].type, bindings(depth, out));
        if (type && types().is_class(*type) && !types().is_dependent(*type)) return std::nullopt;
      }
      if (out[i]) continue;
      // A pack neither given nor deduced is empty ([temp.arg.explicit]/4).
      if (params[i].pack) {
        out[i] = pack({});
        continue;
      }
      if (!params[i].has_default) {
        if (failure) *failure = TemplateArgumentFailure{TemplateArgumentFailure::Reason::missing, 0, i};
        return std::nullopt;
      }
      TemplateArg d = params[i].default_;
      if (d.kind == TemplateArgKind::type) {
        auto s = substitute(d.type, bindings(depth, out));
        if (!s) return std::nullopt;
        d.type = types().canonical(*s);
      } else if (ins().values.is_dependent(d.value) && !ins().values.is<ast::VDepParam>(d.value)) {
        // A value-dependent default ([temp.param]/16): substituted with the arguments so far.
        auto s = substitute_arg(d, bindings(depth, out), /*default_argument=*/true);
        if (!s) return std::nullopt;
        d = *s;
      } else if (ins().values.is<ast::VDepParam>(d.value)) {
        auto p = ins().values.get<ast::VDepParam>(d.value);
        if (p.depth == dependent_depth && lambda_value_default) {
          auto value = lambda_value_default(tmpl.entity, params[i], bindings(depth, out));
          if (!value) return std::nullopt;
          d = *value;
        } else {
          // `int N = M`: an earlier parameter's argument, converted ([temp.arg.nontype]).
          auto a = p.depth == depth && p.index < i ? out[p.index] : std::nullopt;
          auto pt = substitute(params[i].type, bindings(depth, out));
          auto v = !a                                                 ? std::nullopt
                   : params[i].placeholder != ast::Placeholder::none ? placeholder_value(*a, params[i].placeholder)
                   : pt                                               ? converted_value(*a, *pt)
                                                                      : std::nullopt;
          if (!v) return std::nullopt;
          d = *v;
        }
      } else if (params[i].placeholder == ast::Placeholder::none && types().is_dependent(params[i].type)) {
        // A concrete default of a parameter whose type depends on earlier ones (`T N = 0`,
        // `enable_if_t<C<T>, int> = 0`): converted to the substituted type, whose failure is
        // a deduction failure ([temp.deduct.general]/5).
        auto pt = substitute(params[i].type, bindings(depth, out));
        if (!pt) return std::nullopt;
        if (!types().is_dependent(*pt)) {
          auto v = converted_value(d, types().canonical(*pt));
          if (!v) return std::nullopt;
          d = *v;
        }
      }
      // A placeholder parameter's substituted default deduces its type ([temp.arg.nontype]/1).
      if (params[i].placeholder != ast::Placeholder::none && d.kind == TemplateArgKind::value) {
        auto v = placeholder_value(d, params[i].placeholder);
        if (!v) return std::nullopt;
        d = *v;
      }
      out[i] = d;
    }
    std::vector<TemplateArg> r;
    for (auto& a : out) r.push_back(*a);
    return r;
  }

  // The arguments for which `tmpl` is the function of type `type` ([temp.deduct.decl],
  // [temp.deduct.funcaddr]). A placeholder return in address deduction is checked after
  // instantiating the specialization.
  std::optional<std::vector<TemplateArg>> deduce_declaration(const ast::DeclSema& tmpl, std::optional<QualType> target,
                                                             std::span<const TemplateArg> explicit_args,
                                                             bool address = false,
                                                             bool compare_exception = true) {
    std::vector<ast::TemplateParamSema> params = w_->ins.seqs.elements(tmpl.template_params);
    if (params.empty()) return std::nullopt;
    Deducing deducing(this, params);
    u16 depth = params[0].depth;
    Deductions out(params.size());
    if (!explicit_into(params, explicit_args, out.arguments)) return std::nullopt;
    // [temp.deduct.funcaddr]: without a target there are no types to compare. Explicit
    // and default arguments must provide all arguments that the specialization needs.
    if (!target) return complete(tmpl, params, std::move(out.arguments));
    const auto comparison_type = [&](QualType type) {
      if (compare_exception) return type;
      const TypeRec f = types().rec(type);
      return types().function(f.inner, f.params, f.variadic, f.linkage, f.fn_cv, f.fn_ref);
    };
    const QualType type = comparison_type(*target);
    QualType pattern = comparison_type(tmpl.type);
    TypeRec f = types().rec(pattern);
    const bool deduced_result = address && types().has_placeholder(f.inner);
    if (deduced_result) {
      auto signature = ins().types.get<ast::TFunction>(types().canonical(pattern));
      signature.ret = types().rec(type).inner;
      pattern = ins().intern_type(signature);
    }
    if (!deduce(pattern, type, depth, out) || !merge_array_bounds(out, params)) return std::nullopt;
    auto full = complete(tmpl, params, std::move(out.arguments));
    if (!full || deduced_result) return full;
    auto t = specialization_type(tmpl, *full);
    if (!t || types().canonical(comparison_type(*t)) != types().canonical(type)) return std::nullopt;
    return full;
  }

  // The type of a specialization's declaration: the template's function type with `args`.
  // A trailing return type whose substitution stays dependent, such as `decltype(f(a))` with a
  // dependent call, is read again with the arguments ([temp.deduct.general]/7, #1884).
  std::optional<QualType> specialization_type(const ast::DeclSema& tmpl, std::span<const TemplateArg> args) {
    std::vector<ast::TemplateParamSema> params = w_->ins.seqs.elements(tmpl.template_params);
    auto type = substitute(tmpl.type, Bindings::of(params.empty() ? 0 : params[0].depth, args), tmpl.has_trailing_return);
    if (!type || !tmpl.has_trailing_return || !trailing_return || !types().is_function(*type) ||
        std::ranges::any_of(args, [&](const TemplateArg& a) { return w_->arg_dependent(a); }))
      return type;
    return trailing_return(tmpl, args, *type);
  }

  // ------------------------------------------------------------ partial specializations ([temp.spec.partial])

  // Deduce a partial specialization's parameters from `args`. Its pattern must still be substituted
  // with those bindings and compared with `args` before it matches ([temp.spec.partial.match]/2).
  std::optional<std::vector<TemplateArg>> deduce_partial(std::span<const ast::TemplateParamSema> params,
                                                        std::span<const TemplateArg> pattern, std::span<const TemplateArg> args) {
    if (params.empty()) return std::nullopt;
    Deducing deducing(this, params, true);
    u16 depth = params[0].depth;
    Deductions out(params.size());
    if (!deduce_args(pattern, args, depth, out) || !merge_array_bounds(out, params) ||
        std::ranges::any_of(out.arguments, [](const auto& a) { return !a; })) return std::nullopt;
    std::vector<TemplateArg> r;
    for (const auto& a : out.arguments) r.push_back(*a);
    return r;
  }
  // Whether partial specialization 1 (`p1`, `a1`, constraints `c1`) is more specialized than 2
  // ([temp.spec.partial.order]): as the function templates with one parameter of type `X<a1>` and
  // `X<a2>` order ([temp.func.order]), 2's arguments deduced from 1's with a unique value for each of
  // 1's parameters, and not the converse. When each is at least as specialized as the other, with
  // equal parameter lists and positionally equal arguments, the more constrained one is
  // ([temp.func.order]/6.2, [temp.constr.order]); both normal forms then name the same positions.
  bool more_specialized_partial(std::span<const ast::TemplateParamSema> p1, std::span<const TemplateArg> a1,
                                std::span<const ast::TemplateParamSema> p2, std::span<const TemplateArg> a2,
                                ConstId c1 = ConstId::none, ConstId c2 = ConstId::none) {
    const bool forward = at_least_as_specialized(p1, a1, p2, a2), backward = at_least_as_specialized(p2, a2, p1, a1);
    if (forward != backward) return forward;
    if (!forward || !equivalent_heads(p1, p2) || !std::ranges::equal(a1, a2)) return false;
    return subsumes(c1, c2) && !subsumes(c2, c1);
  }
  // Whether two template-heads have the same parameters, by kind, packness and type
  // ([temp.over.link]/6), type-constraints apart: those count among the constraints.
  bool equivalent_heads(std::span<const ast::TemplateParamSema> p1, std::span<const ast::TemplateParamSema> p2) {
    if (p1.size() != p2.size()) return false;
    for (std::size_t i = 0; i < p1.size(); ++i)
      if (p1[i].kind != p2[i].kind || p1[i].pack != p2[i].pack ||
          (p1[i].kind == TemplateArgKind::value && types().canonical(p1[i].type) != types().canonical(p2[i].type)))
        return false;
    return true;
  }
  // Whether every parameter of `params` can be deduced from template arguments `args` that name
  // them, as a partial specialization's must be ([temp.spec.partial.general]): deduced from
  // `args` with a unique value for each.
  bool deducible(std::span<const ast::TemplateParamSema> params, std::span<const TemplateArg> args) {
    if (params.empty()) return false;
    Deducing deducing(this, params, true);
    auto unique = substitute_args(args, unique_bindings(params));
    Deductions out(params.size());
    out.checking_partial_declaration = true;
    return unique && deduce_args(args, *unique, params[0].depth, out) && merge_array_bounds(out, params) &&
           std::ranges::all_of(out.arguments, [](const auto& a) { return a.has_value(); });
  }
  bool at_least_as_specialized(std::span<const ast::TemplateParamSema> p1, std::span<const TemplateArg> a1,
                               std::span<const ast::TemplateParamSema> p2, std::span<const TemplateArg> a2) {
    if (p1.empty() || p2.empty()) return false;
    auto unique = substitute_args(a1, unique_bindings(p1));
    if (!unique) return false;
    auto deduced = deduce_partial(p2, a2, *unique);
    if (!deduced) return false;
    auto back = substitute_args(a2, Bindings::of(p2[0].depth, *deduced));
    return back && std::ranges::equal(*back, *unique);
  }

  // ------------------------------------------------------------ partial ordering ([temp.func.order])

  // An address compares the full function types, including their return types
  // ([temp.deduct.partial]/3). A call compares only the parameters it supplies.
  std::pair<bool, bool> address_ordering(const ast::DeclSema& f1, const ast::DeclSema& f2) {
    auto at_least = [&](const ast::DeclSema& a, const ast::DeclSema& p) {
      std::vector<ast::TemplateParamSema> ap = ins().seqs.elements(a.template_params);
      std::vector<ast::TemplateParamSema> pp = ins().seqs.elements(p.template_params);
      if (ap.empty() || pp.empty()) return false;
      auto transformed = substitute(a.type, unique_bindings(ap));
      Deductions out(pp.size());
      Deducing deducing(this, pp);
      return transformed && deduce(p.type, *transformed, pp[0].depth, out) && merge_array_bounds(out, pp);
    };
    return {at_least(f1, f2), at_least(f2, f1)};
  }

  // Partial ordering of conversion function templates `f1` and `f2`: by their return types
  // ([temp.deduct.partial]/3.2), without references and top-level cv-qualifiers (/5, /7).
  std::pair<bool, bool> conversion_ordering(const ast::DeclSema& f1, const ast::DeclSema& f2) {
    auto result = [&](QualType t) {
      if (types().is_reference(t)) t = types().rec(t).inner;
      return Types::unqualified(types().canonical(t));
    };
    auto at_least = [&](const ast::DeclSema& a, const ast::DeclSema& p) {
      std::vector<ast::TemplateParamSema> ap = ins().seqs.elements(a.template_params);
      std::vector<ast::TemplateParamSema> pp = ins().seqs.elements(p.template_params);
      if (ap.empty() || pp.empty()) return false;
      auto transformed = substitute(types().rec(a.type).inner, unique_bindings(ap));
      Deductions out(pp.size());
      Deducing deducing(this, pp);
      return transformed && deduce(result(types().rec(p.type).inner), result(*transformed), pp[0].depth, out) &&
             merge_array_bounds(out, pp);
    };
    return {at_least(f1, f2), at_least(f2, f1)};
  }

  // Partial ordering of function templates `f1` and `f2` for a call with `nargs` arguments
  // ([temp.deduct.partial]): whether `f1` is at least as specialized as `f2`, and the converse.
  // `f1` is when `f2`'s parameters can be deduced from `f1`'s function parameter types with a
  // unique type for each of `f1`'s template parameters.
  std::pair<bool, bool> ordering(const ast::DeclSema& f1, const ast::DeclSema& f2, std::size_t nargs) {
    std::vector<ast::TemplateParamSema> p1 = w_->ins.seqs.elements(f1.template_params);
    std::vector<ast::TemplateParamSema> p2 = w_->ins.seqs.elements(f2.template_params);
    if (p1.empty() || p2.empty()) return {false, false};
    Bindings b1 = unique_bindings(p1), b2 = unique_bindings(p2);
    TypeRec t1 = types().rec(f1.type), t2 = types().rec(f2.type);
    // The parameter a call's `i`-th argument meets: a trailing function parameter pack's pattern
    // for each argument past the others.
    struct At {
      QualType type;
      bool pack;
    };
    auto param_at = [&](const TypeRec& t, std::size_t i) -> std::optional<At> {
      std::size_t n = t.params.size();
      if (n > 0 && types().kind(t.params[n - 1]) == TypeKind::pack_expansion && i >= n - 1)
        return At{types().rec(t.params[n - 1]).inner, true};
      if (i < n) return At{t.params[i], false};
      return std::nullopt;
    };
    Deductions out12(p2.size()), out21(p1.size());
    // From position `i` on, where one of them has a function parameter pack: P's pack's pattern
    // deduced from every remaining A at once; an A from a pack deduces no P that is not one
    // ([temp.deduct.partial]/8).
    auto rest = [&](const TypeRec& ta, const Bindings& ba, const TypeRec& tp, std::span<const ast::TemplateParamSema> pp,
                    Deductions& out, std::size_t i) {
      auto xp = param_at(tp, i);
      if (!xp || !xp->pack) return false;
      std::vector<TemplateArg> as;
      for (std::size_t j = i; j < nargs; ++j) {
        auto y = param_at(ta, j);
        if (!y) break;
        auto a = substitute(y->type, ba);
        if (!a) return false;
        as.push_back(y->pack ? type_arg(types().pack_expansion(strip(*a))) : type_arg(strip(*a)));
        if (y->pack) break;
      }
      Deducing deducing(this, pp);
      return deduce_expansion(type_arg(strip(xp->type)), as, pp[0].depth, out);
    };
    bool all12 = true, all21 = true;
    for (std::size_t i = 0; i < nargs; ++i) {
      auto x1 = param_at(t1, i), x2 = param_at(t2, i);
      if (!x1 || !x2) break;
      if (x1->pack || x2->pack) {
        all12 = all12 && rest(t1, b1, t2, p2, out12, i);
        all21 = all21 && rest(t2, b2, t1, p1, out21, i);
        break;
      }
      auto a1 = substitute(x1->type, b1);
      auto a2 = substitute(x2->type, b2);
      // [temp.deduct.partial]/8: an A from a function parameter pack deduces no P that is not one.
      auto compare = [&](const At& p, const std::optional<QualType>& a,
                         std::span<const ast::TemplateParamSema> params,
                         Deductions& out) {
        Deducing deducing(this, params);
        return a && deduce(strip(p.type), strip(*a), params.front().depth, out);
      };
      bool s12 = compare(*x2, a1, p2, out12);
      bool s21 = compare(*x1, a2, p1, out21);
      // /9: when both types were references and deduction succeeds both ways, an lvalue
      // reference beats an rvalue one, then the more cv-qualified referred-to type wins.
      if (s12 && s21 && types().is_reference(x1->type) && types().is_reference(x2->type)) {
        bool l1 = !types().rec(x1->type).rvalue_ref, l2 = !types().rec(x2->type).rvalue_ref;
        Cv c1 = Types::cv(types().canonical(types().referee(x1->type)));
        Cv c2 = Types::cv(types().canonical(types().referee(x2->type)));
        if (l1 != l2) {
          s21 = s21 && !l1;
          s12 = s12 && !l2;
        } else if (c1 != c2) {
          if (within(c2, c1)) s21 = false;
          if (within(c1, c2)) s12 = false;
        }
      }
      all12 = all12 && s12;
      all21 = all21 && s21;
    }
    // [temp.deduct.partial]/12 permits an undeduced template parameter only
    // when it is absent from the types compared for this call.
    auto used_parameters_deduced = [&](const TypeRec& pattern, u16 depth,
                                       const std::vector<std::optional<TemplateArg>>& deduced) {
      std::vector<std::pair<u16, u16>> used;
      for (std::size_t i = 0; i < std::min(nargs, pattern.params.size()); ++i)
        params_in(pattern.params[i], used);
      return std::ranges::all_of(used, [&](auto ref) {
        auto [parameter_depth, index] = ref;
        return parameter_depth != depth || (index < deduced.size() && deduced[index].has_value());
      });
    };
    all12 = all12 && merge_array_bounds(out12, p2) && used_parameters_deduced(t2, p2[0].depth, out12.arguments);
    all21 = all21 && merge_array_bounds(out21, p1) && used_parameters_deduced(t1, p1[0].depth, out21.arguments);
    // [temp.deduct.partial]/11: a trailing function parameter pack breaks a tie only if
    // the other template has no trailing pack and no declared parameter at that position.
    // A parameter with an omitted default argument still occupies its declared position.
    if (all12 && all21) {
      auto trailing = [&](const TypeRec& t) {
        return !t.params.empty() && types().kind(t.params.back()) == TypeKind::pack_expansion;
      };
      const bool pack1 = trailing(t1), pack2 = trailing(t2);
      if (pack2 && !pack1 && t1.params.size() < t2.params.size()) return {true, false};
      if (pack1 && !pack2 && t2.params.size() < t1.params.size()) return {false, true};
    }
    return {all12, all21};
  }
  bool more_specialized(const ast::DeclSema& f1, const ast::DeclSema& f2, std::size_t nargs) {
    auto [a, b] = ordering(f1, f2, nargs);
    return a && !b;
  }

private:
  static constexpr u16 unique_depth = 0x7fff;

  std::optional<QualType> class_member_type(EntityId cls, NameId name, Cv cv) {
    if (member_type) {
      if (auto t = member_type(cls, name)) return types().add_cv(*t, cv);
      return std::nullopt;
    }
    if (const ClassRec* c = classes_->find(cls))
      for (const auto& [n, type, entity] : c->types)
        if (n == name) return types().add_cv(type, cv);
    return std::nullopt;
  }

  enum class BooleanSubstitution { evaluate, defer, discard };

  bool is_projection(ConstId v) {
    return ins().values.is<ast::VDepField>(v) || ins().values.is<ast::VDepConditional>(v);
  }

  std::optional<ConstId> substitute_field_value(ConstId v, const Bindings& b) {
    auto field = ins().values.get<ast::VDepField>(v);
    auto object = substitute_value(field.object, b);
    if (!object) return std::nullopt;
    if (ins().values.is<ast::VDepParam>(*object)) {
      field.object = *object;
      return ins().intern_value(field);
    }
    if (!ins().values.is<ast::VAggregate>(*object)) return std::nullopt;
    const auto& aggregate = ins().values.get<ast::VAggregate>(*object);
    const ClassRec* record = classes_->find(field.owner);
    if (!record || !record->defined || aggregate.type != types().class_type(field.owner))
      return std::nullopt;
    auto member = std::ranges::find(record->fields, field.member, &FieldRec::entity);
    if (member == record->fields.end() || types().canonical(member->type) != field.type ||
        ins().seqs.size(aggregate.elems) != record->fields.size())
      return std::nullopt;
    const u32 index = static_cast<u32>(member - record->fields.begin());
    const ConstId value = ins().seqs.at(aggregate.elems, index);
    return ins().values.is<ast::VInt>(value) ? std::optional(value) : std::nullopt;
  }

  std::optional<ConstId> substitute_conditional_operand(const TemplateArg& a, const Bindings& b, bool evaluate) {
    if (ins().values.is<ast::VDepConditional>(a.value)) return substitute_conditional_value(a.value, b, evaluate);
    if (!ins().values.is<ast::VEntity>(a.value)) return substitute_value(a.value, b);
    if (!evaluate) return a.value;
    if (!variable_global || Types::is_volatile(a.type)) return std::nullopt;
    auto g = variable_global(ins().values.get<ast::VEntity>(a.value).entity);
    if (!g || !g->usable || !g->value || Types::is_volatile(types().canonical(g->type)) ||
        !ins().values.is<ast::VInt>(*g->value))
      return std::nullopt;
    return g->value;
  }

  bool is_operator(ConstId v) {
    return ins().values.is<ast::VDepOp>(v) && ast::is_operator(ins().values.get<ast::VDepOp>(v).op);
  }

  // An operator `VDepOp` with the parameters `b` binds replaced (#1748). While an operand still
  // depends on a template parameter, the operation on the substituted operands. Otherwise the
  // value and type of the expression formed again from them ([temp.deduct.general]/7), or none
  // when that expression is invalid or no constant: a deduction failure ([temp.deduct.general]/8).
  std::optional<TemplateArg> substitute_operator(ConstId v, const Bindings& b) {
    auto formed = substitute_operator_operands(v, b);
    if (!formed) return std::nullopt;
    if (operator_dependent(*formed)) return value_arg(types().builtin(Builtin::dependent), *formed);
    return operator_constant ? operator_constant(*formed) : std::nullopt;
  }
  // A qualified name keeps its qualifier, substituted, so the operator applies to the named
  // object rather than to its value (`&T::value`, `++T::value`).
  std::optional<ConstId> substitute_operator_operands(ConstId v, const Bindings& b) {
    auto op = ins().values.get<ast::VDepOp>(v);
    std::vector<TemplateArg> operands = ins().seqs.elements(op.operands);
    for (TemplateArg& a : operands) {
      if (a.kind == TemplateArgKind::value && is_operator(a.value)) {
        auto inner = substitute_operator_operands(a.value, b);
        if (!inner) return std::nullopt;
        a.value = *inner;
      } else if (a.kind == TemplateArgKind::value && ins().values.is<ast::VDepMember>(a.value)) {
        auto member = ins().values.get<ast::VDepMember>(a.value);
        auto qualifier = substitute(member.qualifier, b);
        if (!qualifier) return std::nullopt;
        member.qualifier = types().canonical(*qualifier);
        a.value = ins().intern_value(member);
      } else if (a.kind == TemplateArgKind::value && ins().values.is<ast::VDepConditional>(a.value)) {
        // A conditional operand (`(E == 1 ? dynamic_extent : E) + 1`) is recorded with a
        // dependent type; once chosen, its alternative has the conditional's own ([expr.cond]/7).
        const QualType type = ins().values.get<ast::VDepConditional>(a.value).type;
        auto chosen = substitute_conditional_value(a.value, b, /*evaluate=*/true);
        if (!chosen) return std::nullopt;
        a.value = *chosen;
        if (!ins().values.is_dependent(*chosen)) a.type = types().canonical(type);
      } else {
        auto s = substitute_arg(a, b);
        if (!s) return std::nullopt;
        a = *s;
      }
    }
    op.operands = ins().intern_seq(std::span<const TemplateArg>(operands));
    return ins().intern_value(op);
  }
  bool operator_dependent(ConstId v) {
    if (ins().values.is<ast::VDepMember>(v)) return types().is_dependent(ins().values.get<ast::VDepMember>(v).qualifier);
    if (!is_operator(v)) return ins().values.is_dependent(v);
    return std::ranges::any_of(ins().seqs.elements(ins().values.get<ast::VDepOp>(v).operands), [&](const TemplateArg& a) {
      return a.kind == TemplateArgKind::value ? operator_dependent(a.value) : w_->arg_dependent(a);
    });
  }

  std::optional<ConstId> substitute_conditional_value(ConstId v, const Bindings& b, bool evaluate) {
    auto conditional = ins().values.get<ast::VDepConditional>(v);
    if (evaluate && Types::is_volatile(conditional.type)) return std::nullopt;
    auto operands = ins().seqs.elements(conditional.operands);
    auto guard = substitute_conditional_operand(operands[0], b, evaluate);
    if (!guard) return std::nullopt;
    operands[0].value = *guard;

    std::size_t selected = 0;
    if (evaluate && ins().values.is<ast::VInt>(*guard)) {
      selected = ast::int_bits(ins(), *guard) == ast::Bits128{} ? 2 : 1;
      auto value = substitute_conditional_operand(operands[selected], b, /*evaluate=*/true);
      if (!value) return std::nullopt;
      // Enumeration alternatives already have the result's type ([expr.cond]/7).
      if (ins().values.is<ast::VInt>(*value))
        return types().is_integral(conditional.type) ? ast::convert_integral(ins(), w_->target, *value, conditional.type)
                                                     : *value;
      operands[selected].value = *value;
    }
    for (std::size_t i = 1; i < operands.size(); ++i) {
      if (i == selected) continue;
      auto value = substitute_conditional_operand(operands[i], b, /*evaluate=*/false);
      if (!value) return std::nullopt;
      operands[i].value = *value;
    }
    conditional.operands = ins().intern_seq(std::span<const TemplateArg>(operands));
    return ins().intern_value(conditional);
  }

  std::optional<TemplateArg> substitute_member_value(ConstId v, const Bindings& b) {
    auto member = ins().values.get<ast::VDepMember>(v);
    auto qualifier = substitute(member.qualifier, b);
    if (!qualifier) return std::nullopt;
    if (types().is_dependent(*qualifier)) {
      member.qualifier = types().canonical(*qualifier);
      return value_arg(types().builtin(Builtin::dependent), ins().intern_value(member));
    }
    return member_constant ? member_constant(*qualifier, member.name) : std::nullopt;
  }

  std::optional<ConstId> substitute_concept_value(ConstId v, const Bindings& b) {
    auto ref = ins().values.get<ast::VDepConcept>(v);
    auto args = substitute_args(ins().seqs.elements(ref.args), b);
    if (!args) return std::nullopt;
    if (std::ranges::any_of(*args, [&](const TemplateArg& a) { return w_->arg_dependent(a); })) {
      ref.args = ins().intern_seq(std::span<const TemplateArg>(*args));
      return ins().intern_value(ref);
    }
    return concept_constant ? concept_constant(ref.concept_, *args) : std::nullopt;
  }

  std::optional<TemplateArg> substitute_call_value(ConstId v, const Bindings& b, std::optional<QualType> default_target = {}) {
    auto call = ins().values.get<ast::VDepCall>(v);
    auto args = substitute_args(ins().seqs.elements(call.args), b);
    if (!args) return std::nullopt;
    if (std::ranges::any_of(*args, [&](const TemplateArg& a) { return w_->arg_dependent(a); })) {
      call.args = ins().intern_seq(std::span<const TemplateArg>(*args));
      return value_arg(default_target.value_or(call.result_type), ins().intern_value(call));
    }
    if (default_target) return immediate_default_constant(call.callee, *args, *default_target);
    return call_constant ? call_constant(call.callee, *args) : std::nullopt;
  }

  std::optional<ConstId> substitute_variable_value(ConstId v, const Bindings& b,
                                                  const std::function<std::optional<ConstId>(EntityId)>& read,
                                                  BooleanSubstitution mode = BooleanSubstitution::evaluate) {
    auto ref = ins().values.get<ast::VDepVariable>(v);
    auto args = substitute_args(ins().seqs.elements(ref.args), b);
    if (!args) return std::nullopt;
    auto keep_reference = [&] -> std::optional<ConstId> {
      auto written = substitute_args(ins().seqs.elements(ref.written_args), b);
      if (!written) return std::nullopt;
      ref.args = ins().intern_seq(std::span<const TemplateArg>(*args));
      ref.written_args = ins().intern_seq(std::span<const TemplateArg>(*written));
      return ins().intern_value(ref);
    };
    if (std::ranges::any_of(*args, [&](const TemplateArg& a) { return w_->arg_dependent(a); })) {
      return keep_reference();
    }
    const EntityId spec = specialize_variable(ref.templ, *args);
    if (mode != BooleanSubstitution::evaluate) {
      auto global = variable_global ? variable_global(spec) : std::nullopt;
      auto type = variable_global ? (global ? std::optional(global->type) : std::nullopt)
                                  : declared_variable_type(spec, ref.templ, *args);
      if (!type || !types().is(types().referee(*type), Builtin::bool_)) return std::nullopt;
      if (mode == BooleanSubstitution::discard) {
        if ((!global || !global->usable) && demand_variable) demand_variable(spec, *type);
        return w_->values.integer(types().builtin(Builtin::bool_), false);
      }
      return keep_reference();
    }
    return read ? read(spec) : std::nullopt;
  }

  // The unqualified type of the specialization a dependent `v<args>` names once `b` is bound.
  std::optional<QualType> variable_value_type(ConstId v, const Bindings& b) {
    const auto& ref = ins().values.get<ast::VDepVariable>(v);
    auto args = substitute_args(ins().seqs.elements(ref.args), b);
    if (!args || std::ranges::any_of(*args, [&](const TemplateArg& a) { return w_->arg_dependent(a); })) return std::nullopt;
    auto type = declared_variable_type(specialize_variable(ref.templ, *args), ref.templ, *args);
    if (!type) return std::nullopt;
    return types().canonical(Types::unqualified(types().referee(*type)));
  }

  std::optional<QualType> declared_variable_type(EntityId spec, EntityId templ, std::span<const TemplateArg> args) {
    if (variable_specialization_type)
      if (auto type = variable_specialization_type(spec)) return type;
    if (!template_decl) return std::nullopt;
    auto pattern = template_decl(templ);
    if (!pattern) return std::nullopt;
    auto params = ins().seqs.elements(pattern->template_params);
    return substitute(pattern->type, Bindings::of(params.empty() ? 0 : params.front().depth, args));
  }

  // The selected specialization supplies its own type and constant initializer. Check those
  // before the ordinary non-type argument conversion can change the value's type.
  std::optional<ConstId> bool_variable_value(EntityId spec) {
    if (!variable_global) return std::nullopt;
    auto g = variable_global(spec);
    if (!g || !g->usable || !g->value || !types().is(g->type, Builtin::bool_) ||
        Types::is_volatile(types().canonical(g->type)))
      return std::nullopt;
    if (!ins().values.is<ast::VInt>(*g->value) ||
        !types().is(ins().values.get<ast::VInt>(*g->value).type, Builtin::bool_))
      return std::nullopt;
    return g->value;
  }

  // Preserve the right operand without reading its specialization while the left is dependent.
  std::optional<ConstId> substitute_boolean_operand(ConstId v, const Bindings& b, BooleanSubstitution mode) {
    if (ins().values.is<ast::VDepVariable>(v))
      return substitute_variable_value(v, b, [this](EntityId spec) { return bool_variable_value(spec); }, mode);
    if (!ins().values.is<ast::VDepOp>(v)) return substitute_value(v, b);
    auto op = ins().values.get<ast::VDepOp>(v);
    if (op.op != ast::DepOp::logical_not && op.op != ast::DepOp::logical_and)
      return substitute_value(v, b);
    auto left = substitute_boolean_operand(ins().seqs.at(op.operands, 0).value, b, mode);
    if (!left || !structural_value(*left)) return std::nullopt;
    if (op.op == ast::DepOp::logical_not) return logical_not_value(*left);
    const bool left_dependent = ins().values.is_dependent(*left);
    const bool short_circuited = !left_dependent && ast::int_bits(ins(), *left) == ast::Bits128{};
    auto right_mode = mode;
    if (mode == BooleanSubstitution::evaluate) {
      if (left_dependent) right_mode = BooleanSubstitution::defer;
      else if (short_circuited) right_mode = BooleanSubstitution::discard;
    }
    auto right = substitute_boolean_operand(ins().seqs.at(op.operands, 1).value, b, right_mode);
    if (!right || !structural_value(*right)) return std::nullopt;
    if (mode == BooleanSubstitution::defer || left_dependent || ins().values.is_dependent(*right))
      return conjunction_value(*left, *right);
    if (short_circuited) return *left;
    return *right;
  }

  ConstId logical_not_value(ConstId v) {
    QualType type = types().builtin(Builtin::bool_);
    if (!ins().values.is_dependent(v)) return w_->values.integer(type, ast::int_bits(ins(), v) == ast::Bits128{});
    const std::array operands{value_arg(type, v)};
    return ins().intern_value(ast::VDepOp{ast::DepOp::logical_not, ins().intern_seq(std::span<const TemplateArg>(operands))});
  }

public:
  // Unsupported dependent constructs can still be re-parsed in a template body. Their
  // stand-ins carry no expression identity and must not become operands of an interned value.
  bool structural_operand(QualType t) {
    if (!types().is_dependent(t)) return true;
    TypeRec r = types().rec(t);
    auto all_args = [&](std::span<const TemplateArg> args) {
      return std::ranges::all_of(args, [&](const TemplateArg& a) { return structural_operand(a); });
    };
    switch (r.kind) {
    case TypeKind::builtin: return false;  // Builtin::dependent
    case TypeKind::class_: return all_args(w_->entities.rec(r.entity).args);
    case TypeKind::deferred_alias:
      return (unmangled_signature || structural_operand(r.inner)) && all_args(ins().seqs.elements(r.args));
    case TypeKind::dep_spec:
    case TypeKind::builtin_spec: return all_args(ins().seqs.elements(r.args));
    case TypeKind::array: return structural_operand(r.inner) && structural_value(r.bound_value);
    case TypeKind::pack_index: return (!r.pack || all_args(ins().seqs.elements(r.args))) && structural_value(r.bound_value);
    case TypeKind::decltype_: return structural_value(r.bound_value);
    case TypeKind::pointer:
    case TypeKind::reference:
    case TypeKind::dep_name:
    case TypeKind::transform:
    case TypeKind::pack_expansion: return structural_operand(r.inner);
    case TypeKind::member_pointer: return structural_operand(r.member_owner) && structural_operand(r.inner);
    case TypeKind::function:
      return structural_operand(r.inner) && std::ranges::all_of(r.params, [&](QualType p) { return structural_operand(p); });
    default: return true;
    }
  }
  bool structural_operand(const TemplateArg& a) {
    if (a.kind == TemplateArgKind::pack)
      return std::ranges::all_of(elements(a), [&](const TemplateArg& e) { return structural_operand(e); });
    if (a.kind == TemplateArgKind::value) return structural_value(a.value) && structural_operand(a.type);
    return a.templ != EntityId::none || structural_operand(a.type);
  }
  bool structural_constant(ConstId v) { return structural_value(v); }
private:
  bool structural_value(ConstId v) {
    if (ins().values.is<ast::VDepParam>(v)) return ins().values.get<ast::VDepParam>(v).depth != dependent_depth;
    if (ins().values.is<ast::VDepExpansion>(v)) return structural_value(ins().values.get<ast::VDepExpansion>(v).pattern);
    if (ins().values.is<ast::VDepSizeofPack>(v))
      return std::ranges::all_of(ins().seqs.elements(ins().values.get<ast::VDepSizeofPack>(v).elems),
                                 [&](const TemplateArg& a) { return structural_operand(a); });
    if (ins().values.is<ast::VDepVariable>(v))
      return std::ranges::all_of(ins().seqs.elements(ins().values.get<ast::VDepVariable>(v).args),
                                 [&](const TemplateArg& a) { return structural_operand(a); });
    if (ins().values.is<ast::VDepMember>(v))
      return structural_operand(ins().values.get<ast::VDepMember>(v).qualifier);
    if (ins().values.is<ast::VDepField>(v))
      return structural_value(ins().values.get<ast::VDepField>(v).object);
    if (ins().values.is<ast::VDepConditional>(v))
      return std::ranges::all_of(ins().seqs.elements(ins().values.get<ast::VDepConditional>(v).operands),
                                 [&](const TemplateArg& a) { return structural_operand(a); });
    if (ins().values.is<ast::VDepConcept>(v))
      return std::ranges::all_of(ins().seqs.elements(ins().values.get<ast::VDepConcept>(v).args),
                                 [&](const TemplateArg& a) { return structural_operand(a); });
    if (ins().values.is<ast::VDepCall>(v))
      return std::ranges::all_of(ins().seqs.elements(ins().values.get<ast::VDepCall>(v).args),
                                 [&](const TemplateArg& a) { return structural_operand(a); });
    if (ins().values.is<ast::VDepOp>(v))
      return std::ranges::all_of(ins().seqs.elements(ins().values.get<ast::VDepOp>(v).operands),
                                 [&](const TemplateArg& a) { return structural_operand(a); });
    return true;
  }

  static bool within(Cv a, Cv b) { return (std::to_underlying(a) & ~std::to_underlying(b)) == 0; }

  bool bind(std::vector<std::optional<TemplateArg>>& out, u16 index, TemplateArg v) {
    if (index >= out.size()) return false;
    if (out[index]) return *out[index] == v;  // [temp.deduct.type]/2: one value for each
    out[index] = v;
    return true;
  }

  // A unique type or value for each of a template's parameters ([temp.func.order]/3): a
  // parameter of a depth no template-head has.
  Bindings unique_bindings(std::span<const ast::TemplateParamSema> ps) {
    std::vector<TemplateArg> unique;
    for (const ast::TemplateParamSema& p : ps) {
      if (p.kind == TemplateArgKind::type) unique.push_back(type_arg(types().template_param(unique_depth, p.index, p.pack != 0)));
      else if (p.kind == TemplateArgKind::template_)
        unique.push_back({TemplateArgKind::template_, types().template_param(unique_depth, p.index, p.pack != 0),
                          ConstId::none, {}, EntityId::none, p.concept_template});
      else unique.push_back(value_arg(p.type, w_->ins.intern_value(ast::VDepParam{unique_depth, p.index})));
    }
    return Bindings::of(ps[0].depth, unique);
  }

  // The member alias template `n` of class `c` ([temp.mem]), as lookup at a point finds it, or
  // in the unit's record of `c`.
  std::optional<EntityId> member_template_of(EntityId c, NameId n) {
    if (member_template) return member_template(c, n);
    const ClassRec* cr = classes_->find(c);
    if (!cr) return std::nullopt;
    for (const NestedType& t : cr->alias_templates)
      if (t.name == n) return t.entity;
    return std::nullopt;
  }

  Bindings bindings(u16 depth, const std::vector<std::optional<TemplateArg>>& out) {
    Bindings b;
    b.levels.resize(depth + 1);
    b.levels[depth] = out;
    return b;
  }


  QualType strip(QualType t) {
    t = types().referee(t);
    return Types::unqualified(types().canonical(t));
  }

  World* w_;
  const Classes* classes_;

public:
  ast::Compatibility compatibility = ast::Compatibility::spec;
  bool retain_gcc_concrete_transforms = false;  // substitution into a still-dependent alias-id
  // The definition of a class if it is complete at the deduction's point of use.
  std::function<const ClassRec*(EntityId)> class_definition;
  // The type member of a class with a name, as lookup at a point finds it; set by whoever asks at
  // a point, which `classes_` alone does not know.
  std::function<std::optional<QualType>(EntityId, NameId)> member_type;
  // The member alias template of a class with a name, likewise (`Sema::member_alias_template`).
  std::function<std::optional<EntityId>(EntityId, NameId)> member_template;
  // The scopedness of an enumeration whose record has yet to be published.
  std::function<std::optional<bool>(EntityId)> defining_enum_is_scoped;
  // The declaration of template `templ` with its head, as lookup at a point finds it.
  std::function<std::optional<ast::DeclSema>(EntityId)> template_decl;
  std::function<std::optional<ConstId>(EntityId)> variable_constant;
  std::function<std::optional<TemplateArg>(QualType, NameId)> member_constant;
  std::function<std::optional<ConstId>(EntityId, std::span<const TemplateArg>)> concept_constant;
  std::function<std::optional<TemplateArg>(EntityId, std::span<const TemplateArg>)> call_constant;
  // The value and type of an operator `VDepOp` whose operands no longer depend on a template
  // parameter (#1748); none when the expression it forms is invalid or not a constant.
  std::function<std::optional<TemplateArg>(ConstId)> operator_constant;
  // A directly used default gets converted to its parameter's type with diagnostics at the use.
  std::function<std::optional<TemplateArg>(EntityId, std::span<const TemplateArg>, QualType)> immediate_default_constant;
  // A signature that is never mangled (a deduction guide's): a dependent alias whose expansion
  // has no representation yet, such as a `decltype` of an expression, is still a structural
  // operand, since substitution forms it again from the alias and its arguments (#1781).
  bool unmangled_signature = false;
  std::function<std::optional<QualType>(const ast::DeclSema&, std::span<const TemplateArg>,
                                        const Bindings&, AliasSubstitution)> alias_type;
  std::function<std::optional<interp::GlobalVar>(EntityId)> variable_global;
  std::function<std::optional<QualType>(EntityId)> variable_specialization_type;
  // A function template specialization's type `type` with its trailing return type read again
  // with `args` (`Questions::replay_trailing_return`); none on a substitution failure.
  std::function<std::optional<QualType>(const ast::DeclSema&, std::span<const TemplateArg>, QualType)> trailing_return;
  std::function<std::optional<TemplateArg>(EntityId, const ast::TemplateParamSema&, const Bindings&)> lambda_value_default;
  std::function<void(EntityId, QualType)> demand_variable;
  // Whether a substituted normal form is satisfied (`Questions::satisfied`), for
  // `substitute_for_satisfaction`.
  std::function<std::optional<bool>(ConstId)> satisfied_constraint;
  // `alignof(T)` or `sizeof(T)` of a concrete type substituted for a dependent one: its `size_t`
  // value, none where the query is invalid ([expr.sizeof]/1, [expr.alignof]/1).
  std::function<std::optional<ConstId>(QualType, bool align)> layout_constant;
  std::function<bool(QualType, u64)> array_extent_fits;

private:
  bool check_array_fits(QualType elem, u64 bound) {
    if (array_extent_fits) return array_extent_fits(elem, bound);
    const u64 limit = ast::max_array_bytes(w_->target, compatibility);
    u64 count = bound;
    if (count > limit) return false;
    QualType inner = elem;
    while (types().is_array(inner)) {
      const TypeRec r = types().rec(inner);
      if (r.bound_value == ConstId::none || ins().values.is_dependent(r.bound_value)) return true;
      if (!ast::checked_mul_u64(count, r.bound, count) || count > limit) return false;
      inner = r.inner;
    }
    const TypeRec ir = types().rec(inner);
    if (ir.kind == TypeKind::builtin && w_->target.has(ir.builtin) && ir.builtin != Builtin::void_)
      return ast::array_size_fits(w_->target[ir.builtin].size, count, limit);
    if (ir.kind == TypeKind::pointer || ir.kind == TypeKind::reference)
      return ast::array_size_fits(w_->target.pointer_size, count, limit);
    return true;
  }
  // The template-head whose parameters a deduction deduces, and its packs whose leading elements
  // were specified explicitly ([temp.arg.explicit]/9).
  std::vector<ast::TemplateParamSema> head_;
  std::set<u16> explicit_packs_;
  bool partial_deduction_ = false;
  // Sets `head_` (and clears the explicit packs) for one deduction.
  struct Deducing {
    Templates* t;
    std::vector<ast::TemplateParamSema> saved;
    std::set<u16> saved_explicit;
    bool saved_partial;
    Deducing(Templates* t, std::span<const ast::TemplateParamSema> head, bool partial = false)
        : t(t), saved(std::move(t->head_)), saved_explicit(std::move(t->explicit_packs_)),
          saved_partial(std::exchange(t->partial_deduction_, partial)) {
      t->head_.assign(head.begin(), head.end());
      t->explicit_packs_.clear();
    }
    ~Deducing() {
      t->head_ = std::move(saved);
      t->explicit_packs_ = std::move(saved_explicit);
      t->partial_deduction_ = saved_partial;
    }
  };
};

}  // namespace ycxx::sema
