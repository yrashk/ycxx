// Module implementation unit for ycxx.parse.
// Kept out of parse.cppm so routine edits do not regenerate the ycxx.parse BMI.
module ycxx.parse;

import std;
import ycxx.ast;
import ycxx.engine;
import ycxx.pp;
import ycxx.items;
import ycxx.ir;
import ycxx.irgen;
import ycxx.interp;
import ycxx.sema;
import ycxx.lex;

namespace ycxx::parse {

namespace {
// Whether every class enclosing `cls`, an ordinary class or a class template's specialization or
// pattern, is in a namespace: a class at namespace scope or a member class of one ([class.nest]),
// not a local class. A member class of a class template is a member of the current instantiation
// ([temp.dep.type]), defined again for each specialization ([temp.inst]/3, #1187).
bool classes_in_namespace(Program& p, EntityId cls) {
  EntityId scope = p.world().entities.rec(cls).scope;
  while (scope != EntityId::none && p.world().entities.rec(scope).kind == sema::EntityKind::class_)
    scope = p.world().entities.rec(scope).scope;
  return p.is_namespace(scope);
}
}  // namespace

auto ItemAnalysis::same_friend_parameter_type(QualType a, QualType b, const FriendHeadDepth& head) -> std::optional<bool> {
  using enum sema::TypeKind;
  sema::Types& types = s_.types();
  a = types.canonical(a);
  b = types.canonical(b);
  if (!types.is_dependent(a) || !types.is_dependent(b)) return a == b;
  const auto x = types.rec(a), y = types.rec(b);
  if (x.kind != y.kind || sema::Types::cv(a) != sema::Types::cv(b)) return false;
  auto inner = [&] { return same_friend_parameter_type(x.inner, y.inner, head); };
  switch (x.kind) {
  case template_param:
    return x.index == y.index && x.pack == y.pack && same_friend_parameter_depth(x.depth, y.depth, head);
  case pointer:
  case pack_expansion:
    return inner();
  case reference:
    return x.rvalue_ref == y.rvalue_ref ? inner() : std::optional(false);
  case dep_name:
    return x.name == y.name ? inner() : std::optional(false);
  case transform:
    return x.trait == y.trait ? inner() : std::optional(false);
  case member_pointer:
    if (auto owner = same_friend_parameter_type(x.member_owner, y.member_owner, head); owner != true) return owner;
    return inner();
  case array:
    if (auto bound = same_friend_parameter_value(x.bound_value, y.bound_value, head); bound != true) return bound;
    return inner();
  case class_: {
    const auto& first = s_.world().entities.rec(x.entity);
    const auto& second = s_.world().entities.rec(y.entity);
    if (first.templ == EntityId::none || second.templ == EntityId::none) return std::nullopt;
    if (first.templ != second.templ) return false;
    return same_friend_parameter_args(first.args, second.args, head);
  }
  case dep_spec:
    if (x.index != y.index || x.pack != y.pack || !same_friend_parameter_depth(x.depth, y.depth, head)) return false;
    return same_friend_parameter_args(s_.ins().seqs.elements(x.args), s_.ins().seqs.elements(y.args), head);
  default:
    return std::nullopt;
  }
}

auto ItemAnalysis::templated_friend(const DeclSpec& spec, const parse::Declarator& d, bool own_head) -> void {
  sema::Types& types = s_.types();
  if (!operator_function_ok(d)) return bad();
  const sema::TypeRec& r = types.rec(d.type);
  if (r.fn_cv != sema::Cv::none || r.fn_ref != ast::RefQual::none) {
    s_.diag(d.name_at, Diag::cv_on_non_member);  // [dcl.fct]/6
    return bad();
  }
  if (spec.is_constinit) {
    s_.diag(spec.begin, Diag::constinit_function);  // [dcl.constinit]/1
    return bad();
  }
  const bool internal = Program::unnamed(p_->ns_of(k_));
  ast::DeclSema sem = class_decl(EntityId::none, true);
  // [temp.friend]/9: in a specialization, a constrained friend does not declare the same function
  // as any declaration in another scope, so each specialization's is its own entity. (For a
  // friend template this holds only when its constraints name the class template's parameters;
  // one whose constraints do not, defined by two specializations, is not diagnosed, as an
  // unconstrained one is not.)
  const auto own_constraints = [&](sema::Fp128 fp) {
    return inst_ && sem.constraints != ConstId::none ? ast::mix(fp, u64(std::to_underlying(inst_->spec))) : fp;
  };
  sem.kind = ast::DeclKind::function;
  sem.type = d.type;
  sem.has_written_noexcept = d.has_noexcept;
  sem.has_trailing_return = d.trailing_return;
  sem.linkage = internal ? ast::Linkage::internal : ast::Linkage::external;
  sem.flags = sema::decl_flag::friend_ | sema::decl_flag::inline_ | sema::decl_flag::definition;
  // A deleted definition ([dcl.fct.def.delete]/1): selecting it is ill-formed.
  if (deleted_body()) sem.flags |= sema::decl_flag::deleted;
  if (spec.is_constexpr) sem.flags |= sema::decl_flag::constexpr_;
  if (spec.is_consteval) sem.flags |= sema::decl_flag::consteval_;
  if (r.variadic) sem.flags |= sema::decl_flag::variadic;
  std::vector<ast::ParamSema> params;
  for (const parse::Param& p : d.params)
    params.push_back({EntityId::none, p.type, p.name, p.default_arg, p.element ? sema::param_flag::pack_element : u16(0)});
  sem.params = b_.seq(std::span<const ast::ParamSema>(params));
  if (own_head) {
    // Its head, positional, and its constraints are part of it ([temp.over.link]).
    sem.template_params = b_.seq(std::span<const ast::TemplateParamSema>(s_.template_scopes.back()));
    sem.flags |= sema::decl_flag::template_;
    sema::EntityRec e{sema::EntityKind::function_template, d.name, d.type, LangLinkage::cxx, sem.linkage, {}, ns_entity()};
    e.head = head_fp(s_.template_scopes.back());
    sem.constraints = associated_constraints();
    sem.head_constraint = head_constraint_;
    sem.trailing_constraint = trailing_constraint_;
    e.constraints = own_constraints(constraints_fp_);
    sem.entity = s_.world().entities.entity(e);
  } else {
    // Its trailing requires-clause is part of its identity ([basic.scope.scope]/4) and of its
    // viability ([over.match.viable]/3).
    sema::EntityRec e{sema::EntityKind::function, d.name, d.type, LangLinkage::cxx, sem.linkage, {}, ns_entity()};
    sem.constraints = trailing_requires_;
    sem.trailing_constraint = trailing_constraint_;
    e.constraints = own_constraints(member_constraints_fp());
    sem.entity = s_.world().entities.entity(e);
  }
  // A dependent noexcept-specifier is evaluated for each specialization when it is needed
  // ([except.spec]/13), in the specialization's scope. A bare `noexcept`, which the templated
  // declarator leaves out of the function type, is recorded without tokens: non-throwing.
  if (d.noexcept_tokens || (d.has_noexcept && !d.noexcept_condition))
    p_->member_exceptions_.emplace(sem.entity, Program::MemberException{k_, d.noexcept_tokens});
  // A function the namespace defined already is redefined ([basic.def.odr]/1); two
  // specializations defining one function are `instantiate_class`'s to report.
  if (inst_ && !own_head) {
    const auto known = p_->definitions_.find(std::to_underlying(sem.entity));
    const bool ours = known != p_->definitions_.end() && known->second == k_;
    if (!ours && p_->function_defined_before(sem.entity, inst_->point)) {
      s_.diag(d.name_at, Diag::redefinition, d.name);
      return bad();
    }
  }
  decls_.push_back(sem);
  p_->templated_friend_items_.insert(k_);
  // Its declaration, an ordinary class's or a class template specialization's, not the
  // pattern's: what makes it constexpr or consteval ([dcl.constexpr]), and for a template the
  // definition its specializations are instantiated from (`Program::instance`).
  if (inst_ || p_->enclosing_heads(k_).empty()) p_->declared(sem, k_);
}

auto ItemAnalysis::friend_function_template(const DeclSpec& spec, const parse::Declarator& d) -> void {
  sema::Types& types = s_.types();
  if (!operator_function_ok(d)) return bad();
  const sema::TypeRec& r = types.rec(d.type);
  if (r.fn_cv != sema::Cv::none || r.fn_ref != ast::RefQual::none) {
    s_.diag(d.name_at, Diag::cv_on_non_member);  // [dcl.fct]/6
    return bad();
  }
  if (spec.is_constinit) {
    s_.diag(spec.begin, Diag::constinit_function);  // [dcl.constinit]/1
    return bad();
  }
  const std::vector<ast::TemplateParamSema>& head = s_.template_scopes.back();
  // A class template's definition: its specializations declare the friend, with its arguments.
  if (!inst_) {
    const std::vector<std::vector<ast::TemplateParamSema>> outer = p_->enclosing_heads(k_);
    if (!outer.empty()) {
      // [temp.friend]/9: one whose constraints name an enclosing template's parameter is a
      // definition. A requires-clause's tokens tell; moving the enclosing parameters elsewhere
      // changes a type-constraint that names one.
      sema::Templates t = s_.templates();
      sema::Bindings moved;
      for (const std::vector<ast::TemplateParamSema>& h : outer) {
        if (h.empty()) continue;
        std::vector<ast::TemplateParamSema> far = h;
        for (ast::TemplateParamSema& p : far) {
          p.depth = u16(p.depth + 64);
          if (p.kind == ast::TemplateArgKind::type) p.type = types.template_param(p.depth, p.index, p.pack);
        }
        if (moved.levels.size() <= h.front().depth) moved.levels.resize(h.front().depth + 1);
        for (const sema::TemplateArg& a : t.own_args(far)) moved.levels[h.front().depth].push_back(a);
      }
      const ConstId constraints = associated_constraints();
      const std::optional<ConstId> c = t.substitute_constraint(constraints, moved);
      if (ps_.clause_named_outer || (c && *c != constraints)) {
        s_.diag(d.name_at, Diag::friend_template_outer_constraint);
        return bad();
      }
      ps_.expect(Tk::semi);
      return;
    }
  }
  const bool nested = !head.empty() && head.front().depth != 0;
  // The head and the type as the namespace's declaration has them, at depth 0 ([temp.over.link]/6).
  std::vector<ast::TemplateParamSema> own = head;
  for (ast::TemplateParamSema& p : own) {
    if (p.kind == ast::TemplateArgKind::value) p.type = s_.rebased(p.type, head);
    p.depth = 0;
  }
  // In a class template's specialization the head is at depth 1, and its constraints with it:
  // they are compared ([temp.over.link]/6), checked ([temp.constr.decl]/3) and mangled
  // (Itanium C++ ABI §5.1.5.7) as the namespace declaration has them, at depth 0 (#1765).
  // The requires-clauses' tokens are fingerprinted at depth 0 already (`clause_depth_base`).
  sema::Templates t = s_.templates();
  std::vector<ast::TemplateParamSema> zero = own;  // a pack's argument is its expansion
  for (ast::TemplateParamSema& p : zero)
    if (p.kind == ast::TemplateArgKind::type) p.type = types.template_param(0, p.index, p.pack);
  const std::vector<sema::TemplateArg> to = nested ? t.own_args(zero) : std::vector<sema::TemplateArg>{};
  const sema::Bindings at_zero = sema::Bindings::of(nested ? head.front().depth : 0, to);
  auto rebased_value = [&](ConstId& v) {
    if (!nested || v == ConstId::none) return true;
    const std::optional<ConstId> r = t.substitute_value(v, at_zero);
    if (r) v = *r;
    return r.has_value();
  };
  auto rebased_constraint = [&](ConstId& c) {
    if (!nested) return true;
    const std::optional<ConstId> r = t.substitute_constraint(c, at_zero);
    if (r) c = *r;
    return r.has_value();
  };
  auto unsupported = [&] {
    s_.diag(d.name_at, Diag::not_supported, Tk::kw_friend);
    return bad();
  };
  // A type-constraint is its concept and the arguments after the parameter's own: only these move.
  for (ast::TemplateParamSema& p : own) {
    if (!nested || !s_.world().ins.values.is<ast::VDepConcept>(p.type_constraint)) continue;
    auto c = s_.world().ins.values.get<ast::VDepConcept>(p.type_constraint);
    const auto args = t.substitute_args(s_.world().ins.seqs.elements(c.args), at_zero);
    if (!args) return unsupported();
    c.args = s_.world().ins.intern_seq(std::span<const sema::TemplateArg>(*args));
    p.type_constraint = s_.world().ins.intern_value(c);
  }
  const QualType type = s_.rebased(d.type, head);
  ast::DeclSema sem = class_decl(EntityId::none, false);
  sem.kind = ast::DeclKind::function;
  sem.type = type;
  sem.has_written_noexcept = d.has_noexcept;
  sem.has_trailing_return = d.trailing_return;
  sem.linkage = Program::unnamed(p_->ns_of(k_)) ? ast::Linkage::internal : ast::Linkage::external;
  sem.flags = sema::decl_flag::friend_ | sema::decl_flag::template_;
  if (spec.is_constexpr) sem.flags |= sema::decl_flag::constexpr_;
  if (spec.is_consteval) sem.flags |= sema::decl_flag::consteval_;
  if (r.variadic) sem.flags |= sema::decl_flag::variadic;
  std::vector<ast::ParamSema> params;
  for (const parse::Param& p : d.params)
    params.push_back({EntityId::none, s_.rebased(p.type, head), p.name, NodeId::none,
                      p.element ? sema::param_flag::pack_element : u16(0)});
  sem.params = b_.seq(std::span<const ast::ParamSema>(params));
  sem.template_params = b_.seq(std::span<const ast::TemplateParamSema>(own));
  const sema::Fp128 clauses_fp = constraints_fp_;
  ConstId constraints = associated_constraints();
  if (nested) {
    if (!rebased_constraint(constraints)) return unsupported();
    constraints_fp_ = clauses_fp;
    for (const std::vector<ConstId>* list : {&s_.head_constraints, &abbreviated_constraints_})
      for (ConstId tc : *list) {
        if (!rebased_constraint(tc)) return unsupported();
        constraints_fp_ = ast::mix(constraints_fp_, s_.world().ins.values.fp(tc));
      }
  }
  sem.constraints = constraints;
  // What its name encodes when no namespace declaration is reachable.
  sem.head_constraint = head_constraint_;
  sem.trailing_constraint = trailing_constraint_;
  if (!rebased_value(sem.head_constraint.expression) || !rebased_value(sem.trailing_constraint.expression))
    return unsupported();
  const EntityId target = d.qualified ? *d.scope.ns : ns_entity();
  sema::EntityRec e{sema::EntityKind::function_template, d.name, type, LangLinkage::cxx, sem.linkage, {}, target};
  e.head = head_fp(own);
  e.constraints = constraints_fp_;
  if (d.qualified || spec.is_inline) {
    std::optional<ast::DeclSema> earlier;
    const auto candidates = q_.namespace_members(target, d.name, /*type_only=*/false, /*direct_only=*/!d.qualified);
    for (const auto& candidate : candidates) {
      if (candidate.kind != ast::DeclKind::function || !(candidate.flags & sema::decl_flag::template_)) continue;
      const auto& entity = s_.world().entities.rec(candidate.entity);
      if (entity.scope != target || entity.lang != LangLinkage::cxx ||
          entity.head != e.head || entity.constraints != e.constraints ||
          types.canonical(candidate.type) != types.canonical(type)) continue;
      if (earlier && earlier->entity != candidate.entity) {
        s_.diag(d.name_at, Diag::ambiguous_name, d.name);
        return bad();
      }
      earlier = candidate;
    }
    if (!earlier) {
      s_.diag(d.name_at, d.qualified ? Diag::no_friend_match : Diag::inline_friend_requires_prior, d.name);
      return bad();
    }
    // [dcl.inline]/5: a non-defining inline friend follows an inline declaration.
    if (spec.is_inline && !(earlier->flags & (sema::decl_flag::constexpr_ | sema::decl_flag::consteval_)) &&
        !p_->inline_declared(earlier->entity, k_)) {
      s_.diag(spec.begin, Diag::inline_friend_requires_prior, d.name);
      return bad();
    }
    if ((earlier->flags ^ sem.flags) & sema::decl_flag::consteval_) {
      s_.diag(d.name_at, Diag::consteval_redeclared, d.name);
      return bad();
    }
    if ((earlier->flags ^ sem.flags) & sema::decl_flag::constexpr_) {
      s_.diag(d.name_at, Diag::constexpr_redeclared, d.name);
      return bad();
    }
    if (d.qualified) {
      // The function template's pattern defers its exception specification ([except.spec]/13).
      // Compare known potentially-throwing and non-throwing declarations before granting access.
      std::optional<bool> prior = types.rec(earlier->type).fn_noexcept;
      if (const auto spec = p_->member_exceptions_.find(earlier->entity); spec != p_->member_exceptions_.end()) {
        prior = true;
        if (spec->second.condition_tokens) {
          const auto pattern = p_->member_exception_patterns_.find(spec->second.item);
          prior = pattern != p_->member_exception_patterns_.end() && pattern->second
              ? pattern->second->nonthrowing : std::nullopt;
        }
      }
      bool ok = true;
      bool dependent = false;
      const bool current = d.has_noexcept && ps_.noexcept_value(d.noexcept_condition, ok, &dependent);
      if (!ok) return bad();
      if (prior != (dependent ? std::nullopt : std::optional(current))) {
        s_.diag(d.name_at, Diag::friend_template_exception_specification, d.name);
        return bad();
      }
    }
    sem.entity = earlier->entity;
    sem.linkage = earlier->linkage;
    if (spec.is_inline) sem.flags |= sema::decl_flag::inline_;
  } else {
    // A matching namespace declaration publishes the same entity.
    sem.entity = s_.world().entities.entity(e);
  }
  decls_.push_back(sem);
  // [basic.lookup.argdep]/4 includes friends of associated classes. Clang excludes
  // a qualified friend template from this lookup.
  if (!d.qualified || s_.compatibility() != ast::Compatibility::clang)
    p_->befriended_template_items_.insert_or_assign(k_, d.qualified);
  ps_.expect(Tk::semi);
}

auto ItemAnalysis::member_alias(const ast::DeclSema& c, NameId name, u32 at, QualType type, bool alias_template) -> bool {
  if (literal_operator_named(name)) {
    s_.diag(at, Diag::literal_operator_scope);
    return false;
  }
  if (s_.types().has_placeholder(type)) {  // [dcl.spec.auto.general]/6
    s_.diag(at, Diag::auto_not_allowed);
    return false;
  }
  // [temp.local]/6: not a template parameter's name; [class.mem.general]: not the class's.
  if (s_.declared_template_param(name)) {
    s_.diag(at, Diag::redeclared_local, name);
    return false;
  }
  if (name == s_.world().entities.rec(c.entity).name) {
    s_.diag(at, Diag::member_named_as_class, name);
    return false;
  }
  if (member_declared(name)) {
    s_.diag(at, Diag::redeclared_member, name);
    return false;
  }
  // A member class of the same name ([basic.scope.scope]/4: a typedef-name and a class name).
  if (auto previous = q_.earlier_member(name, /*type_only=*/true); previous && previous->kind == ast::DeclKind::class_) {
    s_.diag(at, Diag::conflicting_declaration, name);
    return false;
  }
  sema::EntityRec e{alias_template ? sema::EntityKind::alias_template : sema::EntityKind::type_alias, name, {},
                    LangLinkage::cxx, ast::Linkage::none, {}, c.entity};
  if (alias_template) {
    const std::vector<ast::TemplateParamSema>& head = s_.template_scopes.back();
    if (!pack_last(head)) {
      s_.diag(0, Diag::pack_not_last);
      return false;
    }
    e.head = head_fp(head);
  }
  ast::DeclSema sem = class_decl(s_.world().entities.entity(e), false);
  sem.kind = ast::DeclKind::type_alias;
  sem.type = type;
  sem.linkage = ast::Linkage::none;
  sem.flags = sema::decl_flag::member;
  if (alias_template) {
    sem.flags |= sema::decl_flag::template_;
    sem.template_params = b_.seq(std::span<const ast::TemplateParamSema>(s_.template_scopes.back()));
  }
  decls_.push_back(sem);
  s_.own.push_back({name, sem});
  // Its declaration, which `Templates::apply_template` reads when it is a template argument.
  if (alias_template) p_->declared(sem, k_);
  return true;
}

auto ItemAnalysis::defaulted_comparison_ok(const parse::Declarator& d, QualType cls, bool member) -> bool {
  sema::Types& types = s_.types();
  const sema::TypeRec f = types.rec(d.type);
  const QualType ref = types.canonical(types.lvalue_ref(types.add_cv(cls, sema::Cv::const_)));
  const QualType value = types.canonical(cls);
  auto all = [&](QualType t) {
    return std::ranges::all_of(f.params, [&](QualType p) { return types.canonical(p) == t; });
  };
  const bool dependent_params = !inst_ && std::ranges::any_of(f.params, [&](QualType p) { return types.is_dependent(p); });
  const bool ok = !f.variadic && (member ? f.params.size() == 1 && (all(ref) || dependent_params) && f.fn_cv == sema::Cv::const_ &&
                                               f.fn_ref != ast::RefQual::rvalue
                                         : f.params.size() == 2 && (all(ref) || all(value) || dependent_params));
  if (!ok) {
    s_.diag(d.name_at, Diag::defaulted_comparison_declaration, cls);
    return false;
  }
  if (s_.ins().names.spelling(d.name) == "operator==" && (inst_ || !types.is_dependent(f.inner)) &&
      types.canonical(f.inner) != types.builtin(sema::Builtin::bool_)) {
    s_.diag(d.name_at, Diag::defaulted_equality_return);
    return false;
  }
  // [class.spaceship]/2: a placeholder is `auto` alone, not `decltype(auto)`, a constrained or
  // cv-qualified `auto`, or one in a compound type.
  if (types.has_placeholder(f.inner)) {
    const sema::TypeRec r = types.rec(f.inner);
    if (r.kind != sema::TypeKind::placeholder || r.decltype_auto || r.entity != EntityId::none ||
        sema::Types::cv(f.inner) != sema::Cv::none) {
      s_.diag(d.name_at, Diag::defaulted_three_way_placeholder);
      return false;
    }
  }
  return true;
}

auto ItemAnalysis::define_namespace_member(const parse::Declarator& d, ast::DeclSema& sem, bool fn, bool definition, u32 ordinal, bool explicit_lang) -> bool {
  const std::string ns = p_->namespace_path(*d.scope.ns);
  const QualType type = s_.types().canonical(sem.type);
  // BOOTSTRAP: -Wmaybe-uninitialized: a value and a flag, not std::optional. At -O3 GCC 16.2
  // reports the optional's payload as possibly uninitialized after `if (!mem)` (#748).
  // Without the bug: `std::optional<ast::DeclSema> mem;`, `mem = ds;`, `mem->entity`.
  ast::DeclSema mem{};
  bool has_mem = false;
  bool member_from_using = false;
  bool ambiguous_imported_targets = false;
  std::optional<std::string> c_namespace;
  bool linkage_conflict = false;
  struct ReturnConflict {
    DeclId declaration;
    EntityId entity;
  };
  std::optional<ReturnConflict> return_conflict;
  bool ambiguous_return_conflict = false;
  for (DeclId p : p_->declared_in(p_->world().ins.names.spelling(d.name), ns, k_, false)) {
    auto ds = p_->decl_sema(p);
    if (!ds || ds->entity == EntityId::none) continue;
    const auto* binding = p_->imported_binding(p);
    const bool from_using = binding && binding->using_binding;
    if (from_using) {
      if (s_.compatibility() == ast::Compatibility::gcc) continue;
      const auto& entities = p_->world().entities;
      EntityId owner = entities.rec(ds->entity).scope;
      // [basic.scope.scope]: a declaration in an inline namespace is nominable in its parent.
      while (owner != *d.scope.ns && owner != binding->outermost_qualifying_namespace && owner != EntityId::none)
        owner = entities.rec(owner).scope;
      if (owner != *d.scope.ns) continue;
    }
    if (ds->anonymous_union_object != EntityId::none) {
      s_.diag(d.name_at, Diag::conflicting_declaration, d.name);
      return false;
    }
    if ((ds->kind == ast::DeclKind::function) != fn) continue;
    const QualType prior_type = s_.types().canonical(ds->type);
    std::optional<std::string> target;
    if (fn && ((ds->flags | sem.flags) & sema::decl_flag::lang_c)) {
      if ((ds->flags | sem.flags) & sema::decl_flag::template_) continue;
      // A using-declaration can expose a name without making the function a member. The
      // C-linkage entity's shared identity cannot identify the earlier declaration's scope.
      const std::string& owner = p_->ns_of(p_->index(p.item));
      std::string candidate = owner;
      while (candidate != ns && p_->is_inline_namespace(candidate, k_)) candidate = Program::parent_of(candidate);
      if (candidate != ns || !Program::encloses(p_->ns_of(k_), owner)) continue;
      target = owner;
    }
    if (fn) {
      if (type != prior_type) {
        // Match the whole function type with only its outer language linkage substituted.
        // An unspecified linkage inherits that of this redeclaration ([dcl.link]).
        auto& ins = p_->world().ins;
        auto inherited = ins.types.get<ast::TFunction>(type);
        const auto declared = ins.types.get<ast::TFunction>(prior_type);
        const bool linkage_matches = inherited.linkage == declared.linkage;
        inherited.linkage = declared.linkage;
        if (ins.intern_type(inherited) != prior_type) {
          // Keep a return mismatch as evidence only if no exact declaration matches.
          // A name exposed by a using-declaration need not be a member of this namespace.
          if (!ambiguous_return_conflict && inherited.ret != declared.ret && (!explicit_lang || linkage_matches) &&
              !s_.types().has_placeholder(inherited.ret) && !s_.types().has_placeholder(declared.ret) &&
              !((ds->flags | sem.flags) & sema::decl_flag::template_)) {
            std::string owner = target.value_or(p_->namespace_path(p_->world().entities.rec(ds->entity).scope));
            while (owner != ns && p_->is_inline_namespace(owner, k_)) owner = Program::parent_of(owner);
            inherited.ret = declared.ret;
            if (owner == ns && ins.intern_type(inherited) == prior_type) {
              if (!return_conflict) return_conflict = ReturnConflict{p, ds->entity};
              else if (return_conflict->entity != ds->entity) ambiguous_return_conflict = true;
            }
          }
          continue;
        }
        if (explicit_lang) {
          linkage_conflict = true;
          continue;
        }
      }
      if (explicit_lang && ((ds->flags ^ sem.flags) & sema::decl_flag::lang_c)) {
        linkage_conflict = true;
        continue;
      }
    }
    // [dcl.meaning.general]: corresponding nominable declarations must agree on the target scope.
    // Clang instead keeps the declaration in the explicitly qualified namespace in this case.
    if (has_mem && mem.entity != ds->entity && (member_from_using || from_using)) {
      const auto& entities = p_->world().entities;
      const EntityId previous_scope = entities.rec(mem.entity).scope;
      const EntityId current_scope = entities.rec(ds->entity).scope;
      if (previous_scope != current_scope) {
        if (s_.compatibility() == ast::Compatibility::spec) {
          s_.diag(d.name_at, Diag::ambiguous_name, d.name);
          return false;
        }
        if (previous_scope == *d.scope.ns) continue;
        if (current_scope != *d.scope.ns) {
          ambiguous_imported_targets = true;
          continue;
        }
        ambiguous_imported_targets = false;
      }
    }
    mem = *ds, has_mem = true;
    member_from_using = from_using;
    c_namespace = std::move(target);
  }
  if (ambiguous_imported_targets) {
    s_.diag(d.name_at, Diag::ambiguous_name, d.name);
    return false;
  }
  if (!has_mem) {
    if (!linkage_conflict && !ambiguous_return_conflict && return_conflict)
      if (const auto earlier = p_->decl_sema(return_conflict->declaration)) {
        conflicting_type(Diag::conflicting_function_return, d.name_at, d.name, *earlier, sem.type);
        return false;
      }
    s_.diag(d.name_at, linkage_conflict ? Diag::linkage_conflict : Diag::no_namespace_member, d.name);
    return false;
  }
  auto latest = p_->declaration(mem.entity, k_);
  if (definition && ((latest && (latest->flags & sema::decl_flag::definition)) ||
                     p_->has_imported_definition(mem.entity, k_))) {
    s_.diag(d.name_at, Diag::redefinition, d.name);
    return false;
  }
  sem.entity = mem.entity;
  sem.linkage = mem.linkage;
  if (fn && type != s_.types().canonical(mem.type)) sem.type = mem.type;
  if (c_namespace && (mem.flags & sema::decl_flag::lang_c)) {
    sem.type = mem.type;
    sem.flags |= sema::decl_flag::lang_c;
    p_->qualified_c_functions_.emplace(std::pair{k_, ordinal}, std::move(*c_namespace));
  }
  return true;
}

auto ItemAnalysis::out_of_class_special(QualType cls, u32 next, u16 flags, const DeclAttributes& attributes) -> void {
  EntityId c = s_.types().class_of(cls);
  for (u32 j = 0; j < next; ++j) ps_.bump();
  bool ctor = !ps_.is(Tk::tilde);
  const bool specialized_destructor = explicit_ && !ctor;
  const bool definition = it_->kind == ItemKind::function;
  const bool late_defaulted = p_->defaulted_body(k_);
  u32 name_at = ps_.pos();
  if (attributes.has_any_init_priority()) {
    s_.diag(name_at, Diag::attributes_not_allowed);
    return bad();
  }
  if (!ctor) ps_.bump();
  ps_.bump();
  EntityId owner = s_.world().entities.rec(c).scope;
  if (specialized_destructor) {
    const auto& entity = s_.world().entities.rec(c);
    if (entity.templ == EntityId::none) {
      s_.diag(name_at, Diag::not_supported, Tk::kw_template);
      return bad();
    }
    if (p_->explicitly_specialized(c, k_)) {
      s_.diag(name_at, Diag::member_of_explicit_specialization, entity.name);
      return bad();
    }
    if (!Program::encloses(p_->ns_of(k_), p_->enclosing_namespace_path(owner))) {
      s_.diag(name_at, Diag::conflicting_declaration, entity.name);
      return bad();
    }
  }
  if (flags & (sema::decl_flag::constexpr_ | sema::decl_flag::consteval_)) {
    while (!p_->is_namespace(owner)) owner = s_.world().entities.rec(owner).scope;
    if (!Program::encloses(p_->ns_of(k_), p_->namespace_path(owner))) {
      s_.diag(name_at, Diag::constructor_namespace);
      return bad();
    }
  }
  s_.current_class = c;
  q_.from = p_->namespace_path(owner);
  // A member class template's constructor or destructor, defined outside it and its class
  // template after both their heads, is not a template of its own ([temp.mem]/1).
  const bool nested_class_heads = [&] {
    if (!two_heads_ || second_head_invented_ || s_.template_scopes.size() != 2) return false;
    const EntityId templ = s_.world().entities.rec(c).templ;
    if (templ == EntityId::none) return false;
    const EntityId outer = s_.world().entities.rec(templ).scope;
    return outer != EntityId::none && s_.world().entities.rec(outer).kind == sema::EntityKind::class_ &&
           s_.world().entities.rec(outer).templ != EntityId::none;
  }();
  if (nested_class_heads) member_template_ = false;
  bool ok = true;
  parse::Parser::Suffix fs;
  // An abbreviated constructor template's definition ([dcl.fct]/22): its invented parameters
  // extend its own head, or make one. After only a class template's head, a second one.
  const bool class_template = s_.world().entities.rec(c).templ != EntityId::none;
  const bool own_head = template_ && (!class_template || (two_heads_ && !nested_class_heads));
  if (abbreviated_parameters(own_head, [&] { fs = ps_.function_suffix(ok); })) {
    if (!ctor) {
      s_.diag(name_at, Diag::auto_not_allowed);
      return bad();
    }
    if (template_ && !own_head) abbreviated_second_head();
    template_ = true;
  }
  if (!ok) return bad();
  bool nonthrowing = ctor && constructor_exception_specifier(fs, cls, ok);
  if (!ok) return bad();
  if (!member_requires_clause(fs.params)) return bad();
  std::vector<QualType> ps;
  for (const parse::Param& p : fs.params) ps.push_back(p.type);
  QualType type = s_.types().function(s_.builtin(sema::Builtin::void_), ps, fs.variadic, LangLinkage::cxx, fs.cv,
                                     ast::RefQual::none, nonthrowing);
  // Complete here: this unit has analysed the class, so it knows the members' declarations.
  const sema::ClassRec* cr = q_.is_complete(c) ? p_->classes_.find(c) : nullptr;
  // A constructor template's definition: the innermost head is its own ([temp.mem]/1).
  const bool member_template = member_template_ || (template_ && s_.world().entities.rec(c).templ == EntityId::none);
  const sema::MemberDeclRec* m = nullptr;
  if (cr)
    for (const sema::MemberDeclRec& r : cr->members)
      if ((ctor ? r.is_ctor : r.is_dtor) && (r.is_virtual || same_function_parameters(r.type, type)) &&
          same_template(r, member_template))
        m = &r;
  if (!m) {
    s_.diag(name_at, Diag::no_member_declared, p_->world().entities.rec(c).name, cls);
    return bad();
  }
  auto md = p_->member_decl(m->entity);
  auto mem = md ? p_->decl_sema(*md) : std::nullopt;
  if (!mem || (!definition && !specialized_destructor)) return bad();
  if ((mem->flags & sema::decl_flag::constexpr_) != (flags & sema::decl_flag::constexpr_)) {
    s_.diag(name_at, Diag::constexpr_redeclared, m->name);
    return bad();
  }
  if ((mem->flags & sema::decl_flag::consteval_) != (flags & sema::decl_flag::consteval_)) {  // [dcl.constexpr]/1
    s_.diag(name_at, Diag::consteval_redeclared, m->name);
    return bad();
  }
  if (ctor && p_->unresolved_special_member_exception(m->entity))
    return bad();  // class completion reports an invalid specification
  const QualType declared_type = mem->type;
  if (ctor && s_.types().rec(declared_type).fn_noexcept != nonthrowing) {
    s_.diag(name_at, Diag::conflicting_declaration, m->name);
    return bad();
  }
  if (!ctor && !late_defaulted && !specialized_destructor && !m->is_virtual) {
    ps_.exception_specifier(fs, ok);
    if (!ok) return bad();
    std::optional<bool> def_noexcept;
    if (fs.has_noexcept) def_noexcept = ps_.noexcept_value(fs.noexcept_condition, ok);
    else if (const auto orig = p_->destructor_declarations_.find(m->entity); orig != p_->destructor_declarations_.end())
      def_noexcept = orig->second.implicit_nonthrowing;
    if (!ok) return bad();
    if (def_noexcept && cr->destructor_noexcept && *cr->destructor_noexcept != *def_noexcept) {
      s_.diag(name_at, Diag::conflicting_declaration, m->name);
      return bad();
    }
  }
  DeclAttributes merged_attrs = attributes;
  {
    const u32 saved = ps_.index();
    DeclAttributes trailing;
    ps_.skip_attributes(&trailing, Parser::attr_std | Parser::attr_gnu);
    if (trailing.has_any_init_priority()) {
      s_.diag(name_at, Diag::attributes_not_allowed);
      return bad();
    }
    merged_attrs.merge(trailing);
    ps_.seek(saved);
  }
  if ((flags & (sema::decl_flag::constexpr_ | sema::decl_flag::consteval_)) &&
      !finish_member_definition_declarator(&merged_attrs))
    return bad();
  if (specialized_destructor && !m->is_virtual) {
    if (!check_destructor_specialization(*cr, *m, fs, name_at, definition, &merged_attrs)) return bad();
  } else if (mem->flags & sema::decl_flag::definition) {
    s_.diag(name_at, Diag::redefinition, m->name);
    return bad();
  }
  if (late_defaulted) {
    if (auto previous = p_->declaration(m->entity, k_); previous && (previous->flags & sema::decl_flag::definition)) {
      s_.diag(name_at, Diag::redefinition, m->name);
      return bad();
    }
    const auto ordinary = fs.params.empty();
    const auto copy_or_move = [&] {
      if (!ctor || fs.params.size() != 1) return false;
      const QualType parameter = fs.params.front().type;
      if (!s_.types().is_reference(parameter)) return false;
      const auto referee = s_.types().canonical(s_.types().referee(parameter));
      return ast::without_cv(referee) == s_.types().canonical(cls) &&
             !sema::Types::is_volatile(referee) &&
             (!s_.types().rec(parameter).rvalue_ref || !sema::Types::is_const(referee));
    }();
    if (!definition || template_ || explicit_ || inst_ || m->is_template || cr->union_ || cr->polymorphic ||
        !cr->bases.empty() || (!ordinary && !copy_or_move) || fs.variadic || fs.cv != sema::Cv::none ||
        fs.ref != ast::RefQual::none ||
        !Program::encloses(p_->ns_of(k_), p_->enclosing_namespace_path(owner)) ||
        std::ranges::any_of(cr->fields, [&](const sema::FieldRec& field) {
          const QualType element = s_.types().innermost_array_element(field.type);
          return !s_.types().is_scalar(element) ||
                 (ctor && ordinary && !field.dmi && sema::Types::is_const(element));
        })) {
      const auto error = !ctor ? Diag::defaulted_destructor_out_of_class
                       : ordinary ? Diag::defaulted_default_constructor_definition : Diag::defaulted_copy_declaration;
      s_.diag(name_at, error);
      return bad();
    }
    // [dcl.fct.def.default]: a later defaulted definition is user-provided and uses
    // the earlier declaration's exception specification.
    if (ctor) {
      if (nonthrowing != s_.types().rec(m->type).fn_noexcept) {
        s_.diag(name_at, Diag::conflicting_declaration, m->name);
        return bad();
      }
    } else {
      ps_.exception_specifier(fs, ok);
      if (!ok) return bad();
      const bool definition_noexcept = !fs.has_noexcept || ps_.noexcept_value(fs.noexcept_condition, ok);
      if (!ok) return bad();
      if (cr->destructor_noexcept != definition_noexcept) {
        s_.diag(name_at, Diag::conflicting_declaration, m->name);
        return bad();
      }
    }
    if (!finish_member_definition_declarator(&merged_attrs)) return bad();
  }
  if (m->is_virtual) {
    if (const auto prior = p_->declaration(m->entity, k_); prior && (prior->flags & sema::decl_flag::definition)) {
      s_.diag(name_at, Diag::redefinition, m->name);
      return bad();
    }
    if (cr->dynamic && !template_ && !inst_) {
      // [except.spec]: the definition repeats the declaration's specification or none.
      ps_.exception_specifier(fs, ok);
      if (!ok) return bad();
      std::optional<bool> nonthrowing;
      if (fs.has_noexcept) nonthrowing = ps_.noexcept_value(fs.noexcept_condition, ok);
      if (!ok) return bad();
      if (nonthrowing && nonthrowing != cr->destructor_noexcept) {
        s_.diag(name_at, Diag::conflicting_declaration, m->name);
        return bad();
      }
      if (fs.cv != sema::Cv::none || !fs.params.empty() || fs.variadic) {
        s_.diag(name_at, Diag::conflicting_declaration, m->name);  // [class.dtor]/1
        return bad();
      }
    } else if (template_ || inst_) {
      // A class template's: each specialization has its own table ([temp.mem.func]).
      ps_.exception_specifier(fs, ok);
      if (!ok) return bad();
      if (fs.cv != sema::Cv::none || !fs.params.empty() || fs.variadic) {
        s_.diag(name_at, Diag::conflicting_declaration, m->name);  // [class.dtor]/1
        return bad();
      }
    } else {
      const bool derived = p_->derived_virtual_destructor_layout(c).has_value();
      if ((!derived && !p_->peer_root_destructor_key(c)) || flags || template_ || explicit_ || inst_ || !it_->has_body() ||
          p_->region().tokens[it_->body_begin].kind != Tk::l_brace ||
          (derived && (it_->body_begin + 1 >= it_->end || p_->region().tokens[it_->body_begin + 1].kind != Tk::r_brace)) ||
          p_->in_attributed_namespace(k_) ||
          layout_attribute(p_->region(), it_->begin, it_->body_begin, LayoutAttributes::any) ||
          !Program::encloses(p_->ns_of(k_), p_->namespace_path(owner)) ||
          fs.cv != sema::Cv::none || !fs.params.empty() || fs.variadic) {
        s_.diag(name_at, Diag::virtual_definition);
        return bad();
      }
      ps_.exception_specifier(fs, ok);
      if (!ok) return bad();
      if (fs.has_noexcept && !ps_.noexcept_value(fs.noexcept_condition, ok)) {
        if (ok) s_.diag(name_at, Diag::conflicting_declaration, m->name);
        return bad();
      }
      if ((!derived && !fs.has_noexcept) || fs.noexcept_condition || !ps_.at_end()) {
        s_.diag(name_at, Diag::virtual_definition);
        return bad();
      }
    }
  }
  if (!ctor && m->is_virtual) {
    const u32 saved = ps_.index();
    DeclAttributes trailing;
    ps_.skip_attributes(&trailing, Parser::attr_std | Parser::attr_gnu);
    if (trailing.has_any_init_priority()) {
      s_.diag(name_at, Diag::attributes_not_allowed);
      return bad();
    }
    merged_attrs.merge(trailing);
    ps_.seek(saved);
  }
  // Its record, rebuilt in this frame (the declaration's lists belong to the class's item).
  ast::DeclSema sem = *mem;
  if (ctor || m->is_virtual || specialized_destructor) sem.has_written_noexcept = fs.has_noexcept;
  if (specialized_destructor) {
    using namespace sema::decl_flag;
    // The written in-class declaration supplies the pattern. This definition names the member
    // of the selected class specialization and supplies its own inline flag ([temp.expl.spec]).
    sem.entity = m->entity;
    sem.type = m->type;
    sem.flags = u16(flags | member | destructor | specialization | (definition ? sema::decl_flag::definition : 0));
    p_->specialization_named_at(sem.entity, name_at);
  } else {
    sem.flags |= flags | sema::decl_flag::definition;
  }
  sem.attributes = b_.seq(std::span<const NodeId>{});
  std::vector<ast::ParamSema> params;
  for (const parse::Param& p : fs.params) params.push_back({EntityId::none, p.type, p.name, p.default_arg, p.element ? sema::param_flag::pack_element : u16(0)});
  sem.params = b_.seq(std::span<const ast::ParamSema>(params));
  // A class template's constructor or destructor defined outside it: the head is its body's; a
  // constructor template's, its own.
  if (member_template) sem.template_params = b_.seq(std::span<const ast::TemplateParamSema>(s_.template_scopes.back()));
  else if (template_) sem.template_params = b_.seq(std::span<const ast::TemplateParamSema>(s_.template_scopes.back()));
  p_->declared(sem, k_);
  declarators_.push_back(s_.node(ast::Declarator{u32(decls_.size()), {}, ConstId::none}, name_at, ps_.pos()));
  decls_.push_back(sem);
  if (sem.entity != EntityId::none) {
    const bool allow_general = !template_ && !member_template;
    const bool has_wasm_fn_attrs =
        !merged_attrs.export_name.empty() || !merged_attrs.import_module.empty() || !merged_attrs.import_name.empty();
    if ((allow_general && (merged_attrs.used || merged_attrs.constructor_priority)) || has_wasm_fn_attrs) {
      auto& sa = p_->symbol_attrs_[std::to_underlying(sem.entity)];
      if (allow_general) {
        sa.used |= merged_attrs.used;
        if (merged_attrs.constructor_priority &&
            (!sa.constructor_priority || *merged_attrs.constructor_priority != 65535u))
          sa.constructor_priority = merged_attrs.constructor_priority;
      }
      if (has_wasm_fn_attrs) {
        if (!merged_attrs.export_name.empty()) sa.export_name = merged_attrs.export_name;
        if (!merged_attrs.import_module.empty()) sa.import_module = merged_attrs.import_module;
        if (!merged_attrs.import_name.empty()) sa.import_name = merged_attrs.import_name;
      }
    }
  }
}

auto ItemAnalysis::check_destructor_specialization(const sema::ClassRec& cls, const sema::MemberDeclRec& member, Parser::Suffix& suffix, u32 name_at, bool definition, DeclAttributes* trailing_out) -> bool {
  if (member.is_deleted || (definition && (!it_->has_body() || p_->region().tokens[it_->body_begin].kind != Tk::l_brace))) {
    s_.diag(name_at, Diag::not_supported, Tk::tilde);
    return false;
  }
  if (definition && p_->explicitly_specialized(member.entity, k_)) {
    const auto key = std::to_underlying(member.entity);
    const auto previous = p_->definitions_.find(key);
    if (previous != p_->definitions_.end() && previous->second >= p_->explicit_specs_.at(key) && previous->second < k_) {
      s_.diag(name_at, Diag::redefinition, member.name);
      return false;
    }
  }
  bool ok = true;
  ps_.exception_specifier(suffix, ok);
  if (!ok) return false;
  // [except.spec]: a destructor without a written specification uses the implicit one.
  const auto original = p_->destructor_declarations_.find(member.entity);
  std::optional<bool> nonthrowing;
  if (suffix.has_noexcept) nonthrowing = ps_.noexcept_value(suffix.noexcept_condition, ok);
  else if (original != p_->destructor_declarations_.end()) nonthrowing = original->second.implicit_nonthrowing;
  if (!ok) return false;
  if (nonthrowing != cls.destructor_noexcept) {
    s_.diag(name_at, Diag::conflicting_declaration, member.name);
    return false;
  }
  if (definition) return finish_member_definition_declarator(trailing_out);
  DeclAttributes trailing;
  ps_.skip_attributes(&trailing, Parser::attr_std | Parser::attr_gnu);
  if (trailing.has_any_init_priority()) {
    s_.diag(name_at, Diag::attributes_not_allowed);
    return false;
  }
  if (trailing_out) trailing_out->merge(trailing);
  return ps_.expect(Tk::semi);
}

auto ItemAnalysis::namespace_definition() -> void {
  braces_closed();
  if (!namespace_head_ok()) return bad();
  if (it_->names.empty()) return;  // an unnamed namespace declares no name
  // [basic.scope.scope]/4, [namespace.def]: a namespace name names nothing else in its scope.
  NameId name = p_->world().ins.names.intern(it_->names.front().name);
  for (DeclId p : q_.visible_decls(name))
    if (auto ds = p_->decl_sema(p); ds && ds->entity != EntityId::none && ds->kind != ast::DeclKind::namespace_ &&
                                    same_scope(*ds)) {
      s_.diag(it_->names.front().offset, Diag::conflicting_declaration, name);
      return bad();
    }
  // `namespace a::b`: one declaration of each namespace it names ([namespace.def]/2); a later
  // component names nothing else in the namespace before it either.
  std::string path = p_->ns_of(k_);
  for (const items::DeclName& n : it_->names) {
    if (&n != &it_->names.front())
      for (DeclId p : p_->declared_in(n.name, path, k_, false, true))
        if (auto ds = p_->decl_sema(p); ds && ds->entity != EntityId::none && ds->kind != ast::DeclKind::namespace_) {
          s_.diag(n.offset, Diag::conflicting_declaration, p_->world().ins.names.intern(n.name));
          return bad();
        }
    path += (path.empty() ? "" : "::") + n.name;
    if (p_->reopened_as_inline(path, k_)) {
      s_.diag(n.offset, Diag::namespace_reopened_inline, p_->world().ins.names.intern(n.name));
      return bad();
    }
    ast::DeclSema sem = class_decl(p_->namespace_entity(path), true);
    sem.kind = ast::DeclKind::namespace_;
    sem.type = s_.builtin(sema::Builtin::void_);
    decls_.push_back(sem);
  }
}

auto ItemAnalysis::namespace_head_ok() -> bool {
  const pp::Region& r = p_->region();
  const u32 end = it_->brace_begin;
  u32 t = it_->declaration_begin();
  auto k = [&](u32 j) { return j < end ? r.tokens[j].kind : Tk::l_brace; };
  auto fail = [&](u32 j, Diag d) {
    s_.diag(std::min(j, end) - it_->begin, d);
    return false;
  };
  auto attributes = [&] {
    bool any = false;
    for (;;) {
      u32 open = k(t) == Tk::l_square ? t
                 : k(t) == Tk::identifier && r.name(r.tokens[t]) == "__attribute__" && k(t + 1) == Tk::l_paren ? t + 1
                                                                                                               : end;
      if (open == end) return any;
      int depth = 0;
      for (t = open; t < end; ++t) {
        Tk x = k(t);
        depth += (x == Tk::l_square || x == Tk::l_paren) - (x == Tk::r_square || x == Tk::r_paren);
        if (depth == 0) break;
      }
      ++t;
      any = true;
    }
  };
  if (k(t) == Tk::kw_export) ++t;
  bool leading_inline = k(t) == Tk::kw_inline;
  if (leading_inline) ++t;
  if (k(t) != Tk::kw_namespace) return true;
  ++t;
  bool before = attributes();
  if (t == end) return true;  // an unnamed namespace
  if (k(t) != Tk::identifier) return fail(t, Diag::expected_namespace_name);
  ++t;
  if (k(t) == Tk::coloncolon) {
    if (before) return fail(it_->begin, Diag::nested_namespace_attributes);
    if (leading_inline) return fail(it_->begin, Diag::nested_namespace_inline);
    while (k(t) == Tk::coloncolon) {
      ++t;
      if (k(t) == Tk::kw_inline) ++t;
      if (k(t) != Tk::identifier) return fail(t, Diag::expected_namespace_name);
      ++t;
    }
    if (t != end) return fail(t, Diag::nested_namespace_attributes);
    return true;
  }
  attributes();
  if (t != end) return fail(t, Diag::expected_namespace_name);
  return true;
}

auto ItemAnalysis::constructor_flags(u32 count, bool destructor, std::optional<u32>* virtual_at, std::optional<u32>* explicit_at, parse::Parser::ExplicitSpec* explicit_spec, DeclAttributes* attributes) -> std::optional<u16> {
  using namespace sema::decl_flag;
  u16 flags = 0;
  u32 end = ps_.pos() + count;
  while (ps_.pos() < end) {
    if (ps_.skip_attributes(attributes, Parser::attr_std | Parser::attr_gnu)) continue;
    Tk kind = ps_.kind();
    if (kind == Tk::kw_consteval || kind == Tk::kw_constexpr) {
      // [dcl.spec]/2: at most one of them.
      if (flags & (kind == Tk::kw_consteval ? constexpr_ : consteval_)) {
        s_.diag(ps_.pos(), Diag::constexpr_specifiers);
        return std::nullopt;
      }
    }
    if (kind == Tk::kw_consteval) {
      if (destructor) {  // [dcl.constexpr]/2
        s_.diag(ps_.pos(), Diag::consteval_destructor);
        return std::nullopt;
      }
      if (flags & consteval_) s_.diag(ps_.pos(), Diag::duplicate_specifier, kind);
      flags |= consteval_ | inline_;  // [dcl.constexpr]/1: implicitly inline
      ps_.bump();
      continue;
    }
    if (kind == Tk::kw_static) {
      s_.diag(ps_.pos(), Diag::static_constructor);
      return std::nullopt;
    }
    if (kind == Tk::kw_explicit) {
      if (!explicit_at) {
        s_.diag(ps_.pos(), Diag::explicit_placement);
        return std::nullopt;
      }
      if (*explicit_at) {
        s_.diag(ps_.pos(), Diag::duplicate_specifier, kind);
        return std::nullopt;
      }
      *explicit_at = ps_.pos();
      ps_.bump();
      // A value-dependent condition of a constructor template waits for deduction
      // ([over.match.funcs.general]); one that depends only on an enclosing class template's
      // parameters is evaluated when the member is instantiated.
      auto spec = ps_.explicit_specifier(/*want_atom=*/member_template_);
      if (!spec) return std::nullopt;
      if (explicit_spec) *explicit_spec = *spec;
      continue;
    }
    if (kind == Tk::kw_virtual) {
      if (!virtual_at) {
        s_.diag(ps_.pos(), Diag::virtual_constructor);
        return std::nullopt;
      }
      if (*virtual_at) {
        s_.diag(ps_.pos(), Diag::duplicate_specifier, kind);
        return std::nullopt;
      }
      *virtual_at = ps_.pos();
      ps_.bump();
      continue;
    }
    u16 flag = kind == Tk::kw_constexpr ? constexpr_ : inline_;
    if (flags & flag) s_.diag(ps_.pos(), Diag::duplicate_specifier, kind);
    flags |= flag;
    ps_.bump();
  }
  if (flags & constexpr_) flags |= inline_;  // [dcl.constexpr]
  return flags;
}

auto ItemAnalysis::special_member(const ast::DeclSema& c, bool ctor, u16 flags, std::optional<u32> virtual_at, parse::Parser::ExplicitSpec explicit_spec, const DeclAttributes& attributes) -> void {
  sema::Types& types = s_.types();
  u32 name_at = ps_.pos();
  if (attributes.has_any_init_priority()) {
    s_.diag(name_at, Diag::attributes_not_allowed);
    return bad();
  }
  if (!ctor) ps_.bump();
  NameId name = ctor ? p_->world().entities.rec(c.entity).name
                     : p_->world().ins.names.intern("~" + std::string(p_->world().ins.names.spelling(p_->world().entities.rec(c.entity).name)));
  ps_.bump();
  bool ok = true;
  parse::Parser::Suffix fs;
  // A placeholder parameter makes an abbreviated constructor template ([dcl.fct]/22, [temp.mem]).
  if (abbreviated_parameters(member_template_, [&] { fs = ps_.function_suffix(ok); })) {
    if (!ctor) {
      s_.diag(name_at, Diag::auto_not_allowed);
      return bad();
    }
    if (p_->local_class_item(k_) != items::none) {  // [temp.mem]/2
      s_.diag(name_at, Diag::local_class_member_template);
      return bad();
    }
    member_template_ = true;
  }
  if (!ok) return bad();
  if (ctor && (fs.cv != sema::Cv::none || ps_.is(Tk::amp) || ps_.is(Tk::ampamp))) {
    s_.diag(name_at, Diag::qualified_constructor);
    return bad();
  }
  const bool overrides = !ctor && overrides_virtual_destructor(c.entity);
  const bool is_virtual = virtual_at.has_value() || overrides;
  const bool defaulted = p_->defaulted_body(k_);
  // A dependent base's destructor can be virtual: the specialization decides what it defaults.
  const bool deferred_defaulting = !ctor && defaulted && may_override_dependent_base(false);
  const bool ordinary_defaulting = defaulted && !is_virtual && !deferred_defaulting;
  const bool defaulted_default = ordinary_defaulting && ctor && fs.params.empty() && !fs.variadic;
  const bool defaulted_dtor = ordinary_defaulting && !ctor;
  // BOOTSTRAP: -Wmaybe-uninitialized: a pair and a flag, not std::optional. At -O3 GCC 16.2
  // reports the optional's payload as possibly uninitialized at `*exception_tokens`, read
  // under `if (exception_tokens)` (#748). Without the bug:
  //   std::optional<std::pair<u32, u32>> exception_tokens;
  std::pair<u32, u32> exception_tokens{};
  bool has_exception_tokens = false;
  bool written_noexcept = false;
  if (!member_template_ && s_.template_scopes.empty() && !inst_ &&
      ps_.is(Tk::kw_noexcept) && ps_.kind(1) == Tk::l_paren) {
    const u32 begin = ps_.index();
    ps_.bump();
    ps_.bump();
    unsigned depth = 1;
    while (!ps_.at_end() && depth) {
      if (ps_.is(Tk::l_paren)) ++depth;
      if (ps_.is(Tk::r_paren)) --depth;
      ps_.bump();
    }
    if (depth || ps_.is(Tk::kw_noexcept) || ps_.is(Tk::kw_throw)) {
      s_.diag(ps_.pos(), Diag::unexpected_token, ps_.kind());
      return bad();
    }
    fs.has_noexcept = true;
    exception_tokens = {begin, ps_.index()};
    has_exception_tokens = true;
  } else if (ctor) {
    written_noexcept = constructor_exception_specifier(fs, c.type, ok);
  }
  if (!ok) return bad();
  std::optional<bool> destructor_noexcept;
  if (!ctor) {
    if (is_virtual && !virtual_member_scope(c.entity, virtual_at.value_or(name_at))) return bad();
    if (fs.cv != sema::Cv::none || ps_.is(Tk::amp) || ps_.is(Tk::ampamp) || !fs.params.empty() || fs.variadic) {
      s_.diag(name_at, Diag::not_supported, Tk::tilde);
      return bad();
    }
    if (!has_exception_tokens) {
      ps_.exception_specifier(fs, ok);
      if (!ok) return bad();
      if (fs.has_noexcept) {
        destructor_noexcept = ps_.noexcept_value(fs.noexcept_condition, ok);
        if (!ok) return bad();
      }
    }
    DeclAttributes trailing_attrs;
    ps_.skip_attributes(&trailing_attrs, Parser::attr_std | Parser::attr_gnu);
    if (trailing_attrs.has_any_init_priority()) {
      s_.diag(name_at, Diag::attributes_not_allowed);
      return bad();
    }
    if (!member_virt_specifiers(overrides)) return bad();
    if (is_virtual && !ps_.at_end() && !ps_.is(Tk::semi)) {
      ps_.unsupported(ps_.pos());
      return bad();
    }
    if ((is_virtual || deferred_defaulting) && defaulted) flags |= sema::decl_flag::constexpr_ | sema::decl_flag::inline_;
    written_noexcept = (is_virtual || defaulted_dtor) && destructor_noexcept.value_or(false);
  }
  // A constructor's or prospective destructor's trailing requires-clause ([class.mem.general],
  // [class.dtor]/4), before its ctor-initializer or body.
  if (!member_requires_clause(fs.params)) return bad();
  if (ordinary_defaulting) {
    // [dcl.fct.def.default]: a first in-class defaulted special member. What its class makes of
    // it is decided when the class is complete (`defaulted_constructors`).
    if (!finish_member_definition_declarator()) return bad();
    auto copy_reference = [&] {
      if (fs.params.size() != 1 || fs.variadic) return false;
      const parse::Param& p = fs.params.front();
      if (p.default_arg != NodeId::none || p.default_tokens) return false;
      const auto ref = types.rec(p.type);
      return ref.kind == sema::TypeKind::reference &&
             sema::Types::unqualified(types.canonical(ref.inner)) == types.canonical(c.type);
    };
    if (member_template_ || !(defaulted_dtor || defaulted_default || copy_reference())) {
      s_.diag(name_at, Diag::defaulted_copy_declaration);
      return bad();
    }
    if (!classes_in_namespace(*p_, c.entity)) {
      s_.diag(name_at, Diag::not_supported, Tk::kw_default);
      return bad();
    }
    // A first-declaration defaulted special member is inline and, when constexpr-suitable,
    // implicitly constexpr ([dcl.fct.def.default]).
    flags |= sema::decl_flag::constexpr_ | sema::decl_flag::inline_;
  } else if (ctor && (flags & (sema::decl_flag::constexpr_ | sema::decl_flag::consteval_)) && it_->has_body() &&
             !finish_member_definition_declarator()) {
    return bad();
  }
  if (ctor && !member_virt_specifiers(false)) return bad();
  if (ctor) {
    const u32 saved = ps_.index();
    DeclAttributes trailing_attrs;
    ps_.skip_attributes(&trailing_attrs, Parser::attr_std | Parser::attr_gnu);
    if (trailing_attrs.has_any_init_priority()) {
      s_.diag(name_at, Diag::attributes_not_allowed);
      return bad();
    }
    ps_.seek(saved);
  }
  std::vector<QualType> ps;
  for (const parse::Param& p : fs.params) ps.push_back(p.type);
  // [except.spec]: a defaulted constructor's implicit specification is decided where it is
  // needed (`defaulted_nonthrowing`), a destructor's when its class is complete.
  const bool nonthrowing = fs.has_noexcept ? written_noexcept : defaulted_dtor;
  QualType type = types.function(s_.builtin(sema::Builtin::void_), ps, fs.variadic, LangLinkage::cxx, fs.cv,
                                 ast::RefQual::none, nonthrowing);
  flags |= sema::decl_flag::member | (ctor ? sema::decl_flag::constructor : sema::decl_flag::destructor);
  if (it_->kind == ItemKind::function) flags |= sema::decl_flag::definition | sema::decl_flag::inline_;
  if (deleted_body()) {
    flags |= sema::decl_flag::deleted | sema::decl_flag::definition;
  } else if (ps_.is(Tk::equal)) {
    s_.diag(ps_.pos(), Diag::not_supported, Tk::equal);  // `= default`
    return bad();
  }
  ast::DeclSema sem = class_decl(c.entity, false);
  sem.kind = ast::DeclKind::function;
  sem.type = type;
  sem.has_written_noexcept = fs.has_noexcept;
  sem.linkage = ast::Linkage::external;
  sem.flags = flags;
  sem.is_virtual = is_virtual;
  // A value-dependent condition is not explicit in a pattern: its specializations say
  // ([dcl.fct.spec]). A constructor template's is read again after deduction.
  sem.is_explicit = explicit_spec.value.value_or(false);
  sem.explicit_condition = explicit_spec.atom;
  std::vector<ast::ParamSema> params;
  for (const parse::Param& p : fs.params) params.push_back({EntityId::none, p.type, p.name, p.default_arg, p.element ? sema::param_flag::pack_element : u16(0)});
  if (!defaults_trail(params, fs.params, name_at)) return bad();
  sem.params = b_.seq(std::span<const ast::ParamSema>(params));
  if (member_template_) {
    // A constructor template ([temp.mem]/1): a function template named as its class, whose
    // specializations are constructors (`Sema::specialization`). A destructor is none.
    if (!ctor) {
      s_.diag(name_at, Diag::not_supported, Tk::kw_template);
      return bad();
    }
    sem.template_params = b_.seq(std::span<const ast::TemplateParamSema>(s_.template_scopes.back()));
    sem.flags |= sema::decl_flag::template_;
    sema::EntityRec e{sema::EntityKind::function_template, name, type, LangLinkage::cxx, ast::Linkage::external, {}, c.entity};
    e.head = head_fp(s_.template_scopes.back());
    sem.constraints = associated_constraints();
    sem.head_constraint = head_constraint_;
    sem.trailing_constraint = trailing_constraint_;
    e.constraints = constraints_fp_;
    sem.entity = s_.world().entities.entity(e);
  } else {
    sema::EntityRec e{ctor ? sema::EntityKind::constructor : sema::EntityKind::destructor, name, type,
                      LangLinkage::cxx, ast::Linkage::external, {}, c.entity};
    e.constraints = member_constraints_fp();
    sem.constraints = trailing_requires_;
    sem.trailing_constraint = trailing_constraint_;
    sem.entity = s_.world().entities.entity(e);
  }
  // One declaration of each ([class.mem.general]/5). An exception specification cannot
  // distinguish otherwise identical special members ([over.load]).
  for (u32 m : p_->items().items[it_->parent].members) {
    if (m == k_) break;
    for (const ast::DeclSema& o : p_->world().ins.seqs.elements(earlier(m).decls)) {
      // Different trailing requires-clauses declare different functions ([basic.scope.scope]/4):
      // overloads, or prospective destructors ([class.dtor]/4).
      const bool same_constraints = o.entity != EntityId::none &&
                                    p_->world().entities.rec(o.entity).constraints == member_constraints_fp();
      const bool redeclared_constructor =
          ctor && !member_template_ && (o.flags & sema::decl_flag::constructor) &&
          !(o.flags & sema::decl_flag::template_) &&
          same_function_parameters(o.type, sem.type) && same_constraints;
      const bool redeclared_destructor = !ctor && (o.flags & sema::decl_flag::destructor) && same_constraints;
      if (o.entity == sem.entity || redeclared_constructor || redeclared_destructor) {
        s_.diag(name_at, Diag::redeclared_member, name);
        return bad();
      }
    }
  }
  if (has_exception_tokens) p_->special_member_exception_tokens_.emplace(sem.entity, exception_tokens);
  // A templated constructor's condition, replayed for each specialization when it is needed
  // ([except.spec]/13); `constructor_exception_specifier` kept its tokens.
  if (ctor && fs.noexcept_tokens)
    p_->member_exceptions_.emplace(sem.entity, Program::MemberException{k_, fs.noexcept_tokens});
  if (!ctor) p_->destructor_declarations_.emplace(sem.entity, Program::DestructorDeclaration{name_at, destructor_noexcept, defaulted});
  remember_member_defaults(sem.entity, fs.params);
  p_->declared(sem, k_);
  declarators_.push_back(s_.node(ast::Declarator{u32(decls_.size()), {}, ConstId::none}, name_at, ps_.pos()));
  decls_.push_back(sem);
  if (sem.entity != EntityId::none) {
    const bool allow_general = !member_template_;
    const bool has_wasm_fn_attrs =
        !attributes.export_name.empty() || !attributes.import_module.empty() || !attributes.import_name.empty();
    if ((allow_general && (attributes.used || attributes.constructor_priority)) || has_wasm_fn_attrs) {
      auto& sa = p_->symbol_attrs_[std::to_underlying(sem.entity)];
      if (allow_general) {
        sa.used |= attributes.used;
        if (attributes.constructor_priority &&
            (!sa.constructor_priority || *attributes.constructor_priority != 65535u))
          sa.constructor_priority = attributes.constructor_priority;
      }
      if (has_wasm_fn_attrs) {
        if (!attributes.export_name.empty()) sa.export_name = attributes.export_name;
        if (!attributes.import_module.empty()) sa.import_module = attributes.import_module;
        if (!attributes.import_name.empty()) sa.import_name = attributes.import_name;
      }
    }
  }
  if (it_->kind != ItemKind::function && !ps_.expect(Tk::semi)) bad();
}

auto ItemAnalysis::plain_virtual_signature(const items::Item& source, u32 type_end, u32 name_at, bool check_exception) -> bool {
  const auto& region = p_->region();
  const auto tokens = std::span(region.tokens);
  const u32 begin = source.declaration_begin();
  const u32 end = source.has_body() ? source.body_begin : source.end;
  if (type_end <= begin || name_at + 1 >= end || tokens[name_at].kind != Tk::identifier ||
      tokens[name_at + 1].kind != Tk::l_paren ||
      layout_attribute(region, source.begin, end, LayoutAttributes::any)) return false;
  const auto scalar_specifier = [](Tk kind) {
    return Parser::simple_type_keyword(kind) || kind == Tk::kw_const || kind == Tk::kw_volatile;
  };
  const auto result = tokens.subspan(begin, type_end - begin);
  if (!std::ranges::all_of(result, [&](const lex::Tok& token) {
        return scalar_specifier(token.kind) || token.kind == Tk::kw_virtual;
      })) return false;
  u32 at = name_at + 2;
  while (at < end && tokens[at].kind != Tk::r_paren) {
    const u32 first = at;
    while (at < end && scalar_specifier(tokens[at].kind)) ++at;
    if (at == first || at == end) return false;
    if (tokens[at].kind == Tk::identifier) ++at;
    if (at == end || tokens[at].kind != Tk::comma) break;
    ++at;
  }
  if (at == end || tokens[at].kind != Tk::r_paren) return false;
  if (!check_exception) return true;
  ++at;
  while (at < end && (tokens[at].kind == Tk::kw_const || tokens[at].kind == Tk::kw_volatile)) ++at;
  // The general exception parser does not introduce parameter names in the condition (#219).
  // Require a scope-independent spelling on both declarations of the emitted function.
  if (at + 1 >= end || tokens[at].kind != Tk::kw_noexcept || tokens[at + 1].kind != Tk::l_paren)
    return true;
  return at + 3 < end && (tokens[at + 2].kind == Tk::kw_true || tokens[at + 2].kind == Tk::kw_false) &&
         tokens[at + 3].kind == Tk::r_paren;
}

auto ItemAnalysis::native_virtual_definition(EntityId cls, const sema::ClassRec& record, EntityId function, const parse::Declarator& d, const ast::DeclSema& sem) -> bool {
  const auto slot = sema::native_virtual_root_slot(record, function);
  const bool derived = record.peer_automatic_primary_base != EntityId::none;
  // Check these key definitions as declarations. Native ownership of their RTTI remains unsupported.
  const bool borrowed_key = sema::borrowed_dynamic_cast_key(record, s_.types()) == function;
  if ((!derived && !borrowed_key && record.peer_virtual_layout != sema::PeerVirtualLayout::root) ||
      !slot || template_ || explicit_ || inst_ ||
      sem.storage != ast::Storage::none || (sem.flags & (sema::decl_flag::inline_ | sema::decl_flag::deleted |
                                                        sema::decl_flag::lang_c)) ||
      it_->kind != ItemKind::function || !it_->has_body() || !d.asm_label.empty()) return false;
  const bool key_function = *slot == 0;
  if (key_function && !derived && !borrowed_key && !sema::native_virtual_table_slots(record)) return false;
  const auto& region = p_->region();
  const u32 qualifier_at = it_->begin + d.qualifier_at;
  const u32 name_at = it_->begin + d.name_at;
  if (region.tokens[it_->body_begin].kind != Tk::l_brace ||
      !plain_virtual_signature(*it_, qualifier_at, name_at, /*check_exception=*/true)) return false;
  // The automatic derived layout certifies one written int() override. Its out-of-class
  // definition must also use exactly that prototype, without aliases, attributes or suffixes.
  const u32 begin = it_->declaration_begin();
  if (derived && (!key_function || region.tokens[begin].kind != Tk::kw_int || qualifier_at != begin + 1 ||
                  it_->body_begin != name_at + 3)) return false;

  const auto& entity = s_.world().entities.rec(cls);
  auto defining = p_->class_items_.find(std::to_underlying(cls));
  if (entity.linkage != ast::Linkage::external || defining == p_->class_items_.end()) return false;
  const auto& head = p_->items().items[defining->second];
  const auto key = region.tokens[head.declaration_begin()].kind;
  if (key != Tk::kw_struct && key != Tk::kw_class) return false;
  if (key_function) {
    if (region.first_visibility_pragma && *region.first_visibility_pragma < it_->body_begin) return false;
    const auto& declarations = p_->decls_.at(std::to_underlying(cls));
    if (p_->in_attributed_namespace(k_) || std::ranges::any_of(declarations, [&](const auto& decl) {
          return p_->in_attributed_namespace(decl.first);
        })) return false;
  }

  // Compare the written qualifier with the owning namespace and class to exclude aliases.
  const auto& owner = p_->ns_of(defining->second);
  const auto& here = p_->ns_of(k_);
  if (!Program::encloses(here, owner)) return false;
  std::string full = owner.empty() ? "" : owner + "::";
  full += s_.ins().names.spelling(entity.name);
  full += "::";
  std::string written;
  for (u32 at = qualifier_at; at < name_at; ++at) {
    const auto token = region.tokens[at];
    if (token.kind == Tk::identifier) written += region.name(token);
    else if (token.kind == Tk::coloncolon) written += "::";
    else return false;
  }
  const auto relative = std::string_view(full).substr(here.empty() ? 0 : here.size() + 2);
  if (written != relative && written != full && written != "::" + full) return false;
  if (std::ranges::any_of(head.members, [&](u32 member) {
        return region.tokens[p_->items().items[member].declaration_begin()].kind == Tk::kw_using;
      })) return false;
  // A skipped attribute or an alias in an earlier virtual declaration can change the ABI
  // evidence used to identify the key function and the table entries.
  for (const auto& member : record.members) {
    if (!member.is_virtual) continue;
    const auto decl = p_->member_decl(member.entity);
    if (!decl) return false;
    const auto& source = p_->items().items[p_->index(decl->item)];
    if (source.kind != ItemKind::declaration || source.names.size() != 1) return false;
    const u32 name_at = source.begin + source.names.front().offset;
    if (!plain_virtual_signature(source, name_at, name_at, key_function || member.entity == function)) return false;
  }
  return true;
}

auto AtItem::visible_member_definition(EntityId f) -> std::optional<ast::DeclSema> {
  const auto& entities = p_->world().entities;
  const auto& function = entities.rec(f);
  const auto name = p_->world().ins.names.spelling(function.name);
  const auto scope = p_->enclosing_namespace_path(function.scope);
  const auto limit = namespace_lookup_item();
  if (entities.rec(function.scope).templ != EntityId::none && !p_->explicitly_specialized(function.scope, limit))
    return std::nullopt;
  const bool include_limit = namespace_lookup_includes_item();
  p_->ask(Program::Probe::declares, name, scope);
  for (auto [item, ordinal] : p_->named(name)) {
    if (item > limit || (item == limit && !include_limit)) break;
    const auto& candidate = p_->items().items[item];
    if (!p_->in_global_scope(item) || candidate.kind != ItemKind::function ||
        !p_->ix_->qualified[item] || !Program::passes(*p_->ix_, Program::Probe::declares, scope, item, ordinal)) continue;
    const DeclId id{p_->id(item), ast::make_decl_ord(ast::DeclClass::syntactic, candidate.names[ordinal].ordinal)};
    if (const auto declaration = p_->decl_sema(id); declaration && declaration->entity == f &&
        (declaration->flags & sema::decl_flag::definition)) return declaration;
  }
  return std::nullopt;
}

auto ItemAnalysis::define_member(const DeclSpec& spec, const parse::Declarator& d, ast::DeclSema& sem, bool fn, bool definition, bool has_init) -> bool {
  if (spec.is_static) {
    s_.diag(spec.begin, Diag::static_outside_class);  // [class.static.mfct], [class.static.data]
    return false;
  }
  std::optional<QualType> t = d.scope.type;
  if (!t || !s_.types().is_class(*t)) {
    s_.diag(d.qualifier_at, Diag::not_a_type, d.qualifier);
    return false;
  }
  if (!s_.require_complete(*t, d.qualifier_at)) return false;
  const sema::ClassRec* cr = p_->classes_.find(s_.types().class_of(*t));
  // A dependent class other than the current instantiation: a partial specialization's
  // member ([temp.spec.partial.member]), not supported yet (#88).
  if (!cr) {
    s_.diag(d.qualifier_at, Diag::not_supported, Tk::kw_template);
    return false;
  }
  // `typename C<U>::T` in the definition names the class's own or inherited member type T ([temp.dep.type]/1).
  EntityId cls = s_.types().class_of(*t);
  const auto resolve_own = [&](QualType qt) {
    return s_.templates().resolve_dep_names(
        qt, [&](QualType q, NameId n, std::optional<std::span<const ast::TemplateArg>> args) -> std::optional<QualType> {
          if (!s_.types().is_class(q)) return std::nullopt;
          const EntityId target = s_.types().class_of(q);
          const sema::ClassRec* target_cr = target == cls ? cr : p_->classes_.find(target);
          if (!target_cr) return std::nullopt;
          if (args) {  // `typename C<U>::template M<args>`: the class's member alias template M
            for (const auto& [name, mt, me] : target_cr->alias_templates)
              if (name == n) return s_.templates().apply_template(me, *args);
            return std::nullopt;
          }
          for (const auto& [name, mt, me] : target_cr->types)
            if (name == n) return mt;
          if (auto hit = s_.class_body_type(target, *target_cr, n, std::nullopt, sema::Sema::ClassBodyLookup::qualified);
              hit.found && hit.type)
            return hit.type;
          if (auto r = s_.nested_member(target, n)) return r->first.type;
          return std::nullopt;
        });
  };
  QualType own = resolve_own(sem.type);
  if (s_.types().canonical(own) != s_.types().canonical(sem.type)) sem.type = own;
  const bool deferred_class_exception = fn && !member_template_ && d.has_noexcept && s_.templated() &&
                                        s_.world().entities.rec(cls).templ != EntityId::none;
  const sema::MemberDeclRec* m = nullptr;
  QualType matched_type = sem.type;
  for (const sema::MemberDeclRec& r : cr->members) {
    if (r.name != d.name || r.is_function != fn || !same_template(r, member_template_)) continue;
    auto& types = s_.types();
    QualType candidate_type = sem.type;
    const QualType member_type = resolve_own(r.type);
    // A bare in-class specification already gives the member a nonthrowing type. A written
    // specification on this templated definition still uses the deferred declarator path.
    if (deferred_class_exception && !r.is_virtual && types.rec(r.type).fn_noexcept) {
      const auto f = types.rec(candidate_type);
      candidate_type = types.function(f.inner, f.params, f.variadic, f.linkage, f.fn_cv, f.fn_ref, true);
    }
    // [basic.link]: the definition may supply the outer bound of a static member array.
    const bool completes_array = !fn && r.is_static && types.is_array(member_type) &&
                                 types.is_array(candidate_type) &&
                                 types.rec(member_type).bound_value == ConstId::none &&
                                 types.rec(candidate_type).bound_value != ConstId::none &&
                                 types.rec(member_type).inner == types.rec(candidate_type).inner;
    if (completes_array || types.canonical(member_type) == types.canonical(candidate_type) ||
        (r.is_virtual && same_function_parameters(member_type, sem.type) &&
         types.canonical(types.rec(r.type).inner) == types.canonical(types.rec(sem.type).inner))) {
      if (candidate_type != sem.type && d.noexcept_condition) {
        // [except.spec]: a condition must agree with the earlier bare specification.
        bool ok = true;
        const bool nonthrowing = !s_.dependent(*d.noexcept_condition) && ps_.noexcept_value(d.noexcept_condition, ok);
        if (!ok) return false;
        if (!nonthrowing) {
          s_.diag(d.name_at, Diag::conflicting_declaration, d.name);
          return false;
        }
      }
      m = &r;
      matched_type = candidate_type;
    }
  }
  // An explicit object member function's definition has its `this` too ([basic.scope.scope]/4:
  // a static member with the same parameters does not correspond to it).
  if (!m || (!fn && !m->is_static) || (fn && m->explicit_object != d.explicit_object_at.has_value())) {
    s_.diag(d.name_at, Diag::no_member_declared, d.name, *t);
    return false;
  }
  auto md = p_->member_decl(m->entity);
  auto mem = md ? p_->decl_sema(*md) : std::nullopt;
  if (!mem) return false;
  sem.type = matched_type;
  // [class.mfct]/1, [class.static.data]/3: outside its class a member is only defined, once. An
  // explicit specialization of a member of a class template specialization may be declared,
  // and replaces the member the class's instantiation declared or defined ([temp.expl.spec]).
  if (explicit_) {
    auto latest = p_->declaration(m->entity, k_);
    // A static data member initialized in its class has its initializer ([class.static.data]/4);
    // a specialization cannot give it another.
    if (!fn && has_init && ((mem->flags & sema::decl_flag::definition) || p_->is_lazy_member(m->entity) || p_->has_constant(m->entity))) {
      s_.diag(d.name_at, Diag::redefinition, d.name);
      return false;
    }
    if (definition && latest && (latest->flags & sema::decl_flag::specialization) && (latest->flags & sema::decl_flag::definition)) {
      s_.diag(d.name_at, Diag::redefinition, d.name);
      return false;
    }
    constexpr u16 kept = sema::decl_flag::member | sema::decl_flag::static_;
    sem.flags = u16((sem.flags & ~kept) | (mem->flags & kept));
    sem.explicit_object = mem->explicit_object;
    sem.entity = m->entity;
    sem.linkage = mem->linkage;
    sem.storage = mem->storage;
    return true;
  }
  if (!definition) {
    s_.diag(d.name_at, Diag::conflicting_declaration, d.name);
    return false;
  }
  // [depr.static.constexpr]: a constexpr static data member may be redeclared without an
  // initializer; it stays defined in its class.
  if (!fn && (mem->flags & sema::decl_flag::constexpr_) && !has_init) {
    sem.flags = u16((sem.flags & ~sema::decl_flag::definition) | sema::decl_flag::member | sema::decl_flag::static_);
    sem.entity = m->entity;
    sem.storage = mem->storage;
    return true;
  }
  // [basic.def.odr]: one definition, in the class or after it.
  auto latest = p_->declaration(m->entity, k_);
  if ((mem->flags & sema::decl_flag::definition) || (latest && (latest->flags & sema::decl_flag::definition))) {
    s_.diag(d.name_at, Diag::redefinition, d.name);
    return false;
  }
  if (p_->defaulted_body(k_) && s_.ins().names.spelling(d.name) == "operator=") {
    auto& types = s_.types();
    const auto signature = types.rec(matched_type);
    const auto source = p_->assignment_parameter(*m, *t);
    const EntityId owner = p_->world().entities.rec(cls).scope;
    if (template_ || explicit_ || inst_ || cr->union_ || cr->polymorphic || !cr->bases.empty() || !source ||
        !types.is_reference(*source) || sema::Types::is_volatile(types.canonical(types.referee(*source))) ||
        signature.fn_cv != sema::Cv::none || signature.fn_ref == ast::RefQual::rvalue || signature.variadic ||
        types.canonical(signature.inner) != types.lvalue_ref(*t) ||
        !Program::encloses(p_->ns_of(k_), p_->enclosing_namespace_path(owner)) ||
        std::ranges::any_of(cr->fields, [&](const sema::FieldRec& field) {
          const QualType type = types.canonical(field.type);
          return !types.is_scalar(type) || sema::Types::is_const(type) || sema::Types::is_volatile(type) ||
                 field.no_unique_address;
        })) {
      s_.diag(d.name_at, Diag::defaulted_copy_assignment_declaration);
      return false;
    }
  }
  if (m->is_virtual) {
    if (m->is_consteval != spec.is_consteval) {  // [dcl.constexpr]
      s_.diag(d.name_at, Diag::consteval_redeclared, d.name);
      return false;
    }
    const bool pattern = !inst_ && s_.types().is_dependent(s_.types().class_type(cls));
    if (!cr->dynamic && !pattern && !native_virtual_definition(cls, *cr, m->entity, d, sem)) {
      s_.diag(d.name_at, Diag::virtual_definition);
      return false;
    }
    // Ordinary named declarators defer exception checks. This definition must agree with the
    // in-class virtual declaration, including its already checked exception specification.
    auto& types = s_.types();
    if (d.has_noexcept) {
      bool ok = true;
      bool dependent = pattern && d.noexcept_tokens;
      const bool nonthrowing = !dependent && ps_.noexcept_value(d.noexcept_condition, ok, pattern ? &dependent : nullptr);
      if (!ok) return false;
      const auto f = types.rec(sem.type);
      sem.type = types.function(f.inner, f.params, f.variadic, f.linkage, f.fn_cv, f.fn_ref, nonthrowing && !dependent);
    }
    if (types.canonical(sem.type) != types.canonical(m->type)) {
      s_.diag(d.name_at, Diag::conflicting_declaration, d.name);
      return false;
    }
    sem.is_virtual = true;
  }
  constexpr u16 kept = sema::decl_flag::member | sema::decl_flag::static_ | sema::decl_flag::constexpr_ |
                       sema::decl_flag::consteval_;
  sem.flags = u16((sem.flags & ~kept) | (mem->flags & kept));
  sem.explicit_object = mem->explicit_object;
  sem.entity = m->entity;
  sem.linkage = mem->linkage;
  sem.storage = mem->storage;
  return true;
}

auto ItemAnalysis::member_function_or_static(const DeclSpec& spec, parse::Declarator& d, ast::DeclSema c, bool is_virtual, bool is_final, const sema::MemberDeclRec* overridden) -> bool {
  sema::Types& types = s_.types();
  bool fn = types.is_function(d.type);
  // [dcl.fct]/6: an explicit object member function is neither static nor virtual, and has no
  // cv- or ref-qualifier. Without an implicit object parameter it is declared as a static one is.
  const bool explicit_object = fn && d.explicit_object_at.has_value();
  if (explicit_object) {
    const auto qualifiers = types.rec(d.type);
    if (spec.is_static || is_virtual) {
      s_.diag(*d.explicit_object_at, Diag::explicit_object_specifier, spec.is_static ? Tk::kw_static : Tk::kw_virtual);
      return false;
    }
    if (qualifiers.fn_cv != sema::Cv::none || qualifiers.fn_ref != ast::RefQual::none) {
      s_.diag(*d.explicit_object_at, Diag::explicit_object_qualifier);
      return false;
    }
  }
  const bool no_object = spec.is_static || explicit_object;
  if (fn && !member_operator_ok(d, spec.is_static, explicit_object)) return false;
  if (!defaults_allowed(d.params, fn, d.name)) return false;
  // `template<…> static T v<args> = …;`: a partial specialization of a static data member
  // template ([temp.spec.partial.general]/1, [temp.spec.partial.member]). The declarator stops at
  // `<` when the member template's name was not yet known as one. The partial is analysed as a
  // static data member template whose entity is the partial's (`static_member_template`); its
  // instantiation (`var_`) as the specialization it is the pattern of.
  std::optional<EntityId> partial;
  if (!fn && member_template_ && (d.template_args || ps_.is(Tk::less))) {
    if (!d.template_args) {
      d.template_args_at = ps_.pos();
      d.template_args = ps_.template_argument_list(&d.replay_template_args_at);
      if (!d.template_args) return false;
    }
    if (!var_) {
      const auto tmpl = s_.member_variable_template(c.entity, d.name);
      // One of a base's member template is not in the template's scope ([temp.spec.partial.general]).
      if (!tmpl || s_.world().entities.rec(tmpl->entity).scope != c.entity) {
        s_.diag(d.name_at, Diag::not_a_template, d.name);
        return false;
      }
      const auto full = partial_arguments(*tmpl, *d.template_args, d.template_args_at);
      if (!full) return false;
      partial = s_.variable_specialization(tmpl->entity, *full,
                                           partial_constraints_ == ConstId::none ? sema::Fp128{} : partial_constraints_fp_);
      if (auto prior = p_->declaration(*partial, k_); prior && (prior->flags & sema::decl_flag::definition)) {
        s_.diag(d.name_at, Diag::redefinition, d.name);
        return false;
      }
      if (d.replay_template_args_at)
        p_->partial_replays_.emplace(k_, Program::PartialReplay{*d.replay_template_args_at, *tmpl, s_.dependent_calls});
    }
  }
  if (fn) {
    const auto cv = types.rec(d.type).fn_cv;
    const auto object = no_object ? std::nullopt : std::optional(types.pointer(types.add_cv(c.type, cv)));
    if (!member_requires_clause(d.params, object, p_->items().items[it_->parent].template_depth != 0)) return false;
  }
  bool is_def = it_->kind == ItemKind::function;
  const bool assignment = fn && s_.ins().names.spelling(d.name) == "operator=";
  const bool defaulted = assignment && p_->defaulted_body(k_);
  // [dcl.fct.def.delete]: any member function can be deleted. A deleted copy or move assignment
  // operator is also checked as a special member below.
  const bool deleted = fn && deleted_body();
  const bool deleted_special = deleted && assignment &&
                               p_->assignment_parameter({.name = d.name, .type = d.type, .is_function = true,
                                                         .is_static = spec.is_static, .is_template = member_template_,
                                                         .defaults = {}}, c.type);
  // [class.compare.default]: `bool operator==(const C&) const = default;`, and `<=>` likewise.
  const bool comparison = fn &&
                          (s_.ins().names.spelling(d.name) == "operator==" || s_.ins().names.spelling(d.name) == "operator<=>") &&
                          p_->defaulted_body(k_);
  if (comparison) {
    if (no_object || is_virtual || member_template_) {
      s_.diag(d.name_at, Diag::not_supported, Tk::kw_default);
      return false;
    }
    if (!defaulted_comparison_ok(d, c.type, true)) return false;
  }
  if ((defaulted || deleted_special) && explicit_object) {  // an explicit object assignment operator
    s_.diag(d.name_at, Diag::not_supported, defaulted ? Tk::kw_default : Tk::kw_delete);
    return false;
  }
  if (defaulted || deleted_special) {
    using sema::TypeKind;
    const auto parameter = p_->assignment_parameter({.name = d.name, .type = d.type, .is_function = true,
                                                     .is_static = spec.is_static, .is_template = member_template_,
                                                     .defaults = {}}, c.type);
    const auto& owner = s_.world().entities.rec(c.entity);
    // A member class of a class template, defined in it or outside it, can default or delete
    // its assignment too (#1187): the classes around it are in a namespace.
    const bool member_class = owner.scope != EntityId::none &&
                              s_.world().entities.rec(owner.scope).kind == sema::EntityKind::class_ &&
                              classes_in_namespace(*p_, c.entity);
    const bool supported_class = (p_->is_namespace(p_->outermost_class_scope(c.entity)) &&
                                  (defaulted || (s_.template_scopes.empty() && !inst_) || owner.templ != EntityId::none)) ||
                                 ((defaulted || deleted) && member_class);
    // [class.copy.assign], [dcl.fct.def.delete]: an explicitly deleted move assignment is still a
    // declared overload. A virtual deleted move needs separate support.
    if (!supported_class || (!defaulted && (!parameter || (is_virtual && types.rec(*parameter).rvalue_ref))) ||
        (defaulted && (is_virtual || spec.is_consteval))) {
      s_.diag(d.name_at, Diag::not_supported, defaulted ? Tk::kw_default : Tk::kw_delete);
      return false;
    }
    // A trailing requires-clause must affect overload viability ([over.match.viable], #1417).
    if (deleted && types.rec(*parameter).rvalue_ref && !finish_member_definition_declarator()) return false;
    if (defaulted) {
      if (!finish_member_definition_declarator()) return false;  // a requires-clause
      // [dcl.fct.def.default]: another parameter or return type is ill-formed. Other differences
      // from the implicit declaration make the operator deleted (`defaulted_assignments`).
      const auto f = types.rec(d.type);
      if (!parameter || types.rec(*parameter).kind != TypeKind::reference ||
          types.canonical(f.inner) != types.lvalue_ref(c.type)) {
        s_.diag(d.name_at, Diag::defaulted_copy_assignment_declaration);
        return false;
      }
    }
  }
  ast::DeclSema sem = class_decl(c.entity, false);
  if (!attach_function_annotations(sem, spec, d, fn && !member_template_ && !inst_ &&
                                   s_.template_scopes.empty())) return false;
  sem.type = d.type;
  sem.has_written_noexcept = fn && d.has_noexcept;
  sem.has_trailing_return = fn && d.trailing_return;
  sem.linkage = ast::Linkage::external;
  sem.is_virtual = is_virtual;
  sem.is_final = is_final;
  sem.is_explicit = spec.explicit_at.has_value();
  sem.explicit_object = explicit_object;
  u16 flags = sema::decl_flag::member;
  if (no_object) flags |= sema::decl_flag::static_;
  if (spec.is_constexpr || defaulted || (comparison && !spec.is_consteval)) flags |= sema::decl_flag::constexpr_;
  if (spec.is_consteval) flags |= sema::decl_flag::consteval_;
  if (deleted) flags |= sema::decl_flag::deleted;
  if (spec.is_inline || spec.is_constexpr || spec.is_consteval || is_def) flags |= sema::decl_flag::inline_;
  // A partial specialization, or its instantiation, shares its name with the primary template.
  const bool partial_instance = partial || (!fn && var_ && d.template_args);
  if (!partial_instance &&
      member_declared(d.name, fn ? std::optional(d.type) : std::nullopt, assignment || sem.is_virtual, no_object)) {
    if (fn && s_.ins().names.spelling(d.name) == lex::conversion_function_name)
      s_.diag(d.name_at, Diag::conversion_redeclared, types.rec(d.type).inner);
    else
      s_.diag(d.name_at, Diag::redeclared_member, d.name);
    return false;
  }
  Ex init;
  ConstId value = ConstId::none;
  if (fn) {
    const sema::TypeRec& r = types.rec(d.type);
    if (spec.is_static && r.fn_cv != sema::Cv::none) {
      s_.diag(d.name_at, Diag::cv_on_non_member);  // [class.static.mfct]/2
      return false;
    }
    if (ps_.is(Tk::equal)) {
      if (!is_virtual || is_def || assignment || ps_.kind(1) == Tk::kw_default || ps_.kind(1) == Tk::kw_delete) {
        s_.diag(ps_.pos(), Diag::not_supported, Tk::equal);
        return false;
      }
      // [class.abstract], [class.mem.general]: the post-expansion token must be exactly `0`.
      if (ps_.kind(1) != Tk::int_lit || p_->region().spelling(ps_.tok(1)) != "0" ||
          (ps_.kind(2) != Tk::comma && ps_.kind(2) != Tk::semi)) {
        s_.diag(ps_.pos(), Diag::pure_specifier);
        return false;
      }
      ps_.bump();
      ps_.bump();
      sem.is_pure = true;
    }
    sem.kind = ast::DeclKind::function;
    if (is_def) flags |= sema::decl_flag::definition;
    if (r.variadic) flags |= sema::decl_flag::variadic;
    std::vector<ast::ParamSema> params;
    for (const parse::Param& p : d.params) params.push_back({EntityId::none, p.type, p.name, p.default_arg, p.element ? sema::param_flag::pack_element : u16(0)});
    if (!defaults_trail(params, d.params, d.name_at)) return false;
    sem.params = b_.seq(std::span<const ast::ParamSema>(params));
    if (member_template_) {
      // A member function template: its head, positional, and constraints are part of it
      // ([temp.over.link]).
      sem.template_params = b_.seq(std::span<const ast::TemplateParamSema>(s_.template_scopes.back()));
      flags |= sema::decl_flag::template_;
      sema::EntityRec e{sema::EntityKind::function_template, d.name, d.type, LangLinkage::cxx, ast::Linkage::external, {}, c.entity};
      e.head = head_fp(s_.template_scopes.back());
      sem.constraints = associated_constraints();
      sem.head_constraint = head_constraint_;
      sem.trailing_constraint = trailing_constraint_;
      e.constraints = constraints_fp_;
      sem.entity = s_.world().entities.entity(e);
    } else {
      // A trailing requires-clause is part of its identity ([basic.scope.scope]/4) and of its
      // viability ([over.match.viable]/3).
      sema::EntityRec e{sema::EntityKind::function, d.name, d.type, LangLinkage::cxx, ast::Linkage::external, {}, c.entity};
      e.constraints = member_constraints_fp();
      sem.constraints = trailing_requires_;
      sem.trailing_constraint = trailing_constraint_;
      sem.entity = s_.world().entities.entity(e);
    }
    if (!member_template_ && !inst_ && s_.template_scopes.empty() && d.noexcept_tokens)
      p_->special_member_exception_tokens_.emplace(sem.entity, *d.noexcept_tokens);
    else if (d.noexcept_tokens || (member_template_ && d.has_noexcept && !d.noexcept_condition))
      p_->member_exceptions_.emplace(sem.entity, Program::MemberException{k_, d.noexcept_tokens});
    // A member template's trailing return type, read again in its class for a specialization
    // whose substitution cannot form it ([temp.deduct.general]/7, #1893).
    if (member_template_ && d.trailing_tokens)
      p_->trailing_returns_.emplace(sem.entity, Program::TrailingReturn{k_, *d.trailing_tokens, d.trailing_has_lambda});
    if (overridden) p_->overridden_virtuals_.emplace(sem.entity, overridden->entity);
    remember_member_defaults(sem.entity, d.params);
  } else if (member_template_ && !var_) {
    return static_member_template(spec, d, c, sem, flags, partial);
  } else {
    // A static data member: a declaration, unless inline or constexpr ([class.static.data]).
    // One that is const integral or constexpr may give its value in the class, and is then
    // usable in constant expressions ([expr.const]).
    sem.kind = ast::DeclKind::variable;
    sem.storage = ast::Storage::static_;
    const sema::Sema::ImmediateReferenceScope references(s_, spec.is_constexpr);
    const auto& owner = s_.world().entities.rec(c.entity);
    const sema::Sema::ClassPrefixScope initializer(s_,
        !s_.templated() && owner.templ == EntityId::none ? c.entity : EntityId::none, d.name);
    if (spec.is_constexpr) d.type = types.add_cv(d.type, sema::Cv::const_);
    const sema::Sema::StaticConstexprInitializerScope constexpr_initializer(s_, spec.is_constexpr);
    // The member owns the closure types of its initializer's lambdas; its identity needs no type.
    const sema::EntityRec member{sema::EntityKind::variable, d.name, d.type, LangLinkage::cxx, ast::Linkage::external, {}, c.entity};
    // A static data member template's specialization owns its own ([temp.inst]/7).
    const sema::Sema::ClosureOwnerScope closures(
        s_, var_ ? variable_closures(var_->spec, true)
                 : sema::Sema::ClosureOwner{s_.world().entities.reserve(member),
                                            owner.linkage == ast::Linkage::internal || Program::unnamed(p_->ns_of(k_))
                                                ? ast::Linkage::internal : ast::Linkage::external});
    // A placeholder type is deduced from the initializer in the class ([dcl.type.auto.deduct]),
    // read here, before the member is declared.
    std::optional<Ex> early;
    if (types.has_placeholder(d.type)) {
      std::unique_ptr<sema::Braced> list;
      if (ps_.is(Tk::l_brace) || !deduce_variable(d, list, early) || list) {
        if (ps_.is(Tk::l_brace)) s_.diag(ps_.pos(), Diag::not_supported, Tk::l_brace);
        return false;
      }
    }
    using Replay = Parser::TemplateArgumentReplay;
    const Replay initializer_replay = s_.templated() && !early && (spec.is_inline || spec.is_constexpr)
                                          ? Replay::static_initializer : Replay::none;
    // `static constexpr T a[] = {…}`: the bound from the list ([dcl.array]/8, [class.static.data]/4),
    // read here, before the member is declared with its type. In a class template's definition a
    // pack expansion, or brace elision into a dependent element type, leaves the bound unknown; each
    // specialization reads the list again with the arguments bound and gives the member its type.
    std::unique_ptr<sema::Braced> bounded;
    auto bounded_form = sema::Construction::copy_list;
    bool bounded_layout = false;  // whether the list named a dependent layout argument
    bool dependent_bound = false;
    if (d.unknown_bound && !spec.is_inline && !spec.is_constexpr && (ps_.is(Tk::semi) || ps_.is(Tk::comma))) {
      // This is only a declaration ([class.static.data]); the definition supplies the bound.
      d.type = types.array_unknown(d.type);
      d.unknown_bound = false;
    }
    if (d.unknown_bound) {
      d.unknown_bound = false;
      const bool listed = ps_.is(Tk::l_brace) || (ps_.is(Tk::equal) && ps_.kind(1) == Tk::l_brace);
      if (!(spec.is_inline || spec.is_constexpr) || early ||
          !(listed || (ps_.is(Tk::equal) && ps_.kind(1) == Tk::string_lit))) {
        s_.diag(d.name_at, Diag::not_supported, Tk::l_square);
        return false;
      }
      if (!listed) {
        // `char s[] = "…"`: the bound from the literal, null included ([dcl.init.string]/1); the
        // initialization below checks the element type.
        const u64 n = ps_.literal_at(1).units.size() + 1;
        if (!s_.valid_array_extent(d.type, n, d.name_at)) return false;
        d.type = types.array(d.type, n);
      } else {
        bounded_form = ps_.accept(Tk::equal) ? sema::Construction::copy_list : sema::Construction::direct_list;
        const Parser::TemplateArgumentReplayScope replay(ps_, initializer_replay);
        const auto layout_arguments = ps_.dependent_layout_arguments();
        bool unexpanded = false;
        bounded = ps_.braced_init_list(nullptr, nullptr, &unexpanded);
        bounded_layout = ps_.dependent_layout_arguments() != layout_arguments;
        dependent_bound = unexpanded || types.is_dependent(d.type) ||
                          (s_.is_aggregate(d.type) && std::ranges::any_of(bounded->clauses, [&](const sema::Braced::Clause& c) {
                             return !c.list && !c.designated && c.expr.ok() && types.is_dependent(c.expr.type());
                           }));
        if (dependent_bound) {
          // The pattern's bound is a value-dependent placeholder, `sizeof...` of an unbound pack of
          // the template, so that `sizeof(a)` in the template is value-dependent too
          // ([temp.dep.constexpr]); no specialization reads it, since each one has its own type.
          // An element type that is dependent makes the type dependent by itself.
          std::optional<ConstId> placeholder;
          for (const auto& head : s_.template_scopes | std::views::reverse)
            for (const ast::TemplateParamSema& p : head)
              if (!placeholder && p.pack && !s_.template_args.at(p.depth, p.index))
                placeholder = s_.ins().intern_value(ast::VDepSizeofPack{p.depth, p.index});
          d.type = placeholder ? types.array_dependent(d.type, *placeholder) : types.array_unknown(d.type);
        } else {
          const u64 n = s_.deduce_bound(d.type, *bounded);
          if (n == 0) {  // [dcl.init.aggr]/12: an empty list gives no bound
            s_.diag(bounded->begin, Diag::bound_not_constant);
            return false;
          }
          if (!s_.valid_array_extent(d.type, n, d.name_at)) return false;
          d.type = types.array(d.type, n);
        }
      }
    }
    sem.type = d.type;
    if (s_.compatibility() == ast::Compatibility::clang && !s_.require_concrete_object(d.type, d.name_at))
      return false;
    if (spec.is_inline || spec.is_constexpr) {
      // An inline static member defines an object ([class.static.data]). One whose bound waits
      // for the template's arguments is checked in each specialization.
      if (!dependent_bound &&
          (!s_.require_complete(d.type, d.name_at) || !s_.require_concrete_object(d.type, d.name_at) ||
           !s_.require_supported_virtual_layout(d.type, d.name_at) ||
           !s_.require_valid_object_layout(d.type, d.name_at) ||
           !s_.check_destructor_access(d.type, d.name_at))) return false;
      flags |= sema::decl_flag::definition;
    }
    // A static data member template's specialization: the entity its use named, whose template
    // the class declared ([temp.inst]/7, `Program::variable_instance`).
    sem.entity = var_ ? var_->spec
                      : s_.world().entities.entity(
                            {sema::EntityKind::variable, d.name, d.type, LangLinkage::cxx, ast::Linkage::external, {}, c.entity});
    DeclAttributes combined_static_attrs = spec.attributes;
    combined_static_attrs.merge(d.attributes);
    if (!member_template_ && !combined_static_attrs.export_name.empty()) {
      s_.diag(d.name_at, Diag::attributes_not_allowed);
      return false;
    }
    const QualType init_elem = types.innermost_array_element(d.type);
    if (combined_static_attrs.bad_init_priority ||
        (combined_static_attrs.init_priority &&
         !types.is_dependent(init_elem) && !types.has_placeholder(init_elem) && !types.is_class(init_elem))) {
      s_.diag(d.name_at, Diag::attributes_not_allowed);
      return false;
    }
    if (!member_template_ && combined_static_attrs.visibility == ast::GnuVisibility::hidden)
      sem.hidden_visibility = true;
    else if (!member_template_ && combined_static_attrs.visibility == ast::GnuVisibility::default_)
      sem.explicit_default_visibility = true;
    sem.flags = flags;
    if (sem.entity != EntityId::none && (!member_template_ || var_) &&
        ((!member_template_ && (combined_static_attrs.used || combined_static_attrs.alignas_bytes != 0)) ||
         combined_static_attrs.init_priority)) {
      auto& sa = p_->symbol_attrs_[std::to_underlying(sem.entity)];
      if (!member_template_) {
        sa.used |= combined_static_attrs.used;
        if (combined_static_attrs.alignas_bytes > sa.var_align) sa.var_align = combined_static_attrs.alignas_bytes;
      }
      if (combined_static_attrs.init_priority) sa.init_priority = combined_static_attrs.init_priority;
    }
    // The written list forms here apply to base-free namespace-scope owners.
    const bool braced = ps_.is(Tk::l_brace) || (ps_.is(Tk::equal) && ps_.kind(1) == Tk::l_brace);
    bool list_initialization = false;
    if (braced && (spec.is_inline || spec.is_constexpr) && s_.template_scopes.empty() && !inst_ &&
        p_->is_namespace(p_->outermost_class_scope(c.entity)) && q_.defining_base_records(c.entity).empty()) {
      const QualType element = types.is_array(d.type) ? types.rec(d.type).inner : d.type;
      const bool scalar = types.is_integral(element) || types.is_pointer(element) ||
                          (types.is_value_floating(element) &&
                           ast::computes(ast::float_format(s_.ins(), s_.world().target, element)));
      list_initialization = scalar ||
                            (spec.is_constexpr && ps_.is(Tk::l_brace) && supports_static_constexpr_aggregate(d.type));
    }
    auto declare_member_name = [&] {
      s_.own.push_back({d.name, sem});
      if (!member_value_) p_->declared(sem, k_);
    };
    // [basic.scope.pdecl]: the member's name and type are visible in its initializer.
    const bool visible_in_initializer = list_initialization || !s_.class_prefix_bases(c.entity).empty();
    if (visible_in_initializer) declare_member_name();
    // A member whose initializer is in error is still declared, so its uses say nothing more.
    const u32 ordinal = u32(decls_.size());
    auto declare_member = [&](ConstId v, const Ex& e) {
      if (!visible_in_initializer) declare_member_name();
      declarators_.push_back(s_.node(ast::Declarator{ordinal, sema::Sema::at(e, d.begin), v}, d.begin, ps_.pos()));
      decls_.push_back(sem);
    };
    // [temp.inst]/3: a class template specialization declares its static data members; the
    // initializer of one defined in the class (inline or constexpr) is instantiated when the
    // member is used (`Program::member_value`), from the extent the template's analysis recorded.
    // One whose bound came from its list has read the list already, and is initialized from it.
    if (inst_ && !var_ && !early && !bounded && (spec.is_inline || spec.is_constexpr) &&
        (ps_.is(Tk::equal) || ps_.is(Tk::l_brace)) && member_value_ != ordinal) {
      if (auto initializer = p_->static_initializer(k_, ordinal)) {
        ps_.seek(initializer->end);
        p_->lazy_member(sem.entity, k_, ordinal, *inst_, initializer->dependent_layout);
        declare_member(ConstId::none, {});
        return true;
      }
    }
    // Any other braced initializer ([dcl.init.list]): in a class template, a nested class or a
    // class with bases. Its extent is recorded for the specializations, as an expression's is.
    const bool other_list = !list_initialization && !early && (bounded || braced);
    if (list_initialization || early || other_list || ps_.accept(Tk::equal)) {
      const AtItem::RestoreLayoutMemberDemand restore{q_};
      if (member_value_ == ordinal) q_.layout_member_demand = member_layout_demand_;
      u32 at;
      if (list_initialization) {
        const auto form = ps_.accept(Tk::equal) ? sema::Construction::copy_list : sema::Construction::direct_list;
        at = ps_.pos();
        init = ps_.member_initializer(d.type, true, form);
      } else if (other_list) {
        auto form = bounded_form;
        bool layout = bounded_layout;
        if (!bounded) {
          form = ps_.accept(Tk::equal) ? sema::Construction::copy_list : sema::Construction::direct_list;
          const Parser::TemplateArgumentReplayScope replay(ps_, initializer_replay);
          const auto layout_arguments = ps_.dependent_layout_arguments();
          bounded = ps_.braced_init_list();
          layout = ps_.dependent_layout_arguments() != layout_arguments;
        }
        if (!inst_) p_->set_static_initializer(k_, ordinal, {ps_.index(), layout});
        at = bounded->begin;
        // A bound that waits for the arguments leaves the member's value to each specialization.
        if (dependent_bound) {
          p_->value_dependent_member(sem.entity);
          declare_member(ConstId::none, {});
          return true;
        }
        init = s_.list_init(d.type, *bounded, form, /*extend_reference=*/true);
      } else {
        const Parser::TemplateArgumentReplayScope replay(ps_, initializer_replay);
        // Each specialization reads a const member's initializer again, too.
        const Parser::ReplayedInitializerScope replayed(ps_, s_.templated() && !early);
        const auto layout_arguments = ps_.dependent_layout_arguments();
        Ex e = early ? *early : ps_.assignment_expression();
        if (!inst_)
          p_->set_static_initializer(k_, ordinal, {ps_.index(), ps_.dependent_layout_arguments() != layout_arguments});
        at = e.begin;
        init = types.is_reference(d.type) ? s_.convert(e, d.type, at)
                                          : s_.extended_aggregate(s_.convert(e, d.type, at));
      }
      if (!init.ok()) {
        declare_member(ConstId::none, {});
        return false;
      }
      // Of a dependent type, it may be integral in a specialization, which checks it again.
      bool usable = spec.is_constexpr || (sema::Types::is_const(d.type) && !sema::Types::is_volatile(d.type) &&
                                          (types.is_integral(d.type) || types.is_dependent(d.type)));
      // In a class template, a value-dependent initializer is evaluated in each specialization
      // that uses the member; the template's own uses of it are value-dependent
      // ([temp.dep.constexpr]/2.3, `Sema::static_member`).
      if (s_.dependent(init) || types.is_dependent(d.type)) {
        if (usable) p_->value_dependent_member(sem.entity);
        declare_member(ConstId::none, {});
        return true;
      }
      // An inline one that is not usable in constant expressions is still constant-initialized
      // when it can be ([basic.start.static]); dynamic initialization is not supported yet.
      if (!usable && !spec.is_inline) {
        s_.diag(at, Diag::not_supported, Tk::equal);
        declare_member(ConstId::none, {});
        return false;
      }
      // Scalar lists and aggregate elements use the same constant initializer path ([dcl.init.list]).
      // The general evaluator needs class result storage to return a class value (#25).
      sema::Evaluator evaluator(s_, q_);
      // A character array from a string literal is evaluated by its elements too ([dcl.init.string]).
      const bool aggregate = spec.is_constexpr && (types.is_class(d.type) || types.is_array(d.type)) &&
                             (s_.as<ast::InitList>(init) || s_.as<ast::Lambda>(init));
      sema::Evaluated v = list_initialization || other_list || aggregate ? evaluator.evaluate_initializer(init)
                                                                         : evaluator.evaluate(init);
      // An inline member of a class outside every template that is not constant-initialized is
      // initialized dynamically, as an inline variable is, under a guard ([basic.start.dynamic]).
      const bool object = types.is_class(element_type(d.type)) || types.is_array(d.type);
      const bool dynamic = !v.value && !usable && spec.is_inline && !inst_ && !var_ && s_.template_scopes.empty() &&
                           !types.is_reference(d.type) && s_.folded_immediate_result == EntityId::none &&
                           !p_->constinit_declarations_.contains(sem.entity) && !v.diagnosed_failure() &&
                           (object || sema::has_runtime_code(v.reason));
      if (dynamic) {
        declare_member(ConstId::none, init);
        return true;
      }
      if (!v.value) {
        s_.diag(at, usable ? Diag::not_constant : Diag::nonconstant_initializer, v.reason);
        declare_member(ConstId::none, {});
        return false;
      }
      if (spec.is_constexpr && !evaluator.check_constant_destruction(d.type, *v.value, at)) {
        declare_member(ConstId::none, {});
        return false;
      }
      value = *v.value;
      if (usable) p_->set_constant(sem.entity, value, k_);
      if (member_value_ == ordinal) {
        member_initial_value_ = true;
        p_->set_member_init(sem.entity, value);
      }
    } else if (spec.is_constexpr) {
      s_.diag(d.name_at, Diag::constexpr_uninitialized, d.name);
      declare_member(ConstId::none, {});
      return false;
    } else if (spec.is_inline && !types.is_dependent(d.type) && s_.has_member_inits(d.type)) {
      // Default-initialized, as a namespace-scope variable is: its constructor or default member
      // initializers ([dcl.init.general]/7, [basic.start.static]).
      if (!s_.require_complete(d.type, d.name_at)) return false;
      value = *constant_initializer(s_.default_init(d.type, d.name_at, ps_.pos()));
    }
    declare_member(value, init);
    return true;
  }
  sem.flags = flags;
  {
    DeclAttributes combined = spec.attributes;
    combined.merge(d.attributes);
    if (combined.bad_init_priority || (sem.kind == ast::DeclKind::function && combined.init_priority)) {
      s_.diag(d.name_at, Diag::attributes_not_allowed);
      return false;
    }
    if (sem.entity != EntityId::none) {
      const bool allow_general = !member_template_;
      const bool has_wasm_fn_attrs =
          sem.kind == ast::DeclKind::function &&
          (!combined.export_name.empty() || !combined.import_module.empty() || !combined.import_name.empty());
      if (allow_general) {
        if (sem.kind != ast::DeclKind::function && !combined.export_name.empty()) {
          s_.diag(d.name_at, Diag::attributes_not_allowed);
          return false;
        }
        if (combined.visibility == ast::GnuVisibility::hidden) sem.hidden_visibility = true;
        else if (combined.visibility == ast::GnuVisibility::default_) sem.explicit_default_visibility = true;
      }
      if ((allow_general && (combined.used || combined.alignas_bytes != 0 || combined.constructor_priority ||
                             combined.init_priority || !combined.export_name.empty() ||
                             !combined.import_module.empty() || !combined.import_name.empty())) ||
          has_wasm_fn_attrs) {
        auto& sa = p_->symbol_attrs_[std::to_underlying(sem.entity)];
        if (allow_general) {
          sa.used |= combined.used;
          if (combined.alignas_bytes > sa.var_align) sa.var_align = combined.alignas_bytes;
          if (combined.constructor_priority &&
              (!sa.constructor_priority || *combined.constructor_priority != 65535u))
            sa.constructor_priority = combined.constructor_priority;
          if (sem.kind != ast::DeclKind::function && combined.init_priority) sa.init_priority = combined.init_priority;
        }
        if (allow_general || has_wasm_fn_attrs) {
          if (!combined.export_name.empty()) sa.export_name = combined.export_name;
          if (!combined.import_module.empty()) sa.import_module = combined.import_module;
          if (!combined.import_name.empty()) sa.import_name = combined.import_name;
        }
      }
    }
  }
  s_.own.push_back({d.name, sem});
  p_->declared(sem, k_);
  declarators_.push_back(s_.node(ast::Declarator{u32(decls_.size()), sema::Sema::at(init, d.begin), value}, d.begin, ps_.pos()));
  decls_.push_back(sem);
  return true;
}

auto ItemAnalysis::static_member_template(const DeclSpec& spec, parse::Declarator& d, ast::DeclSema c, ast::DeclSema& sem, u16 flags,
                                          std::optional<EntityId> partial) -> bool {
  sema::Types& types = s_.types();
  if (spec.is_constexpr) d.type = types.add_cv(d.type, sema::Cv::const_);  // [dcl.constexpr]
  const bool has_init = ps_.is(Tk::equal) || ps_.is(Tk::l_brace);
  if (spec.is_constexpr && !has_init) {
    s_.diag(d.name_at, Diag::constexpr_uninitialized, d.name);
    return false;
  }
  sema::EntityRec e{sema::EntityKind::variable_template, d.name, d.type, LangLinkage::cxx, ast::Linkage::external, {}, c.entity};
  e.head = head_fp(s_.template_scopes.back());
  // A class template specialization declares the member template; its initializer is
  // instantiated only for the specializations that are used ([temp.inst]/3, /7).
  const bool skip_initializer = inst_.has_value();
  // A placeholder type stays while the initializer is dependent; each specialization deduces
  // its own ([dcl.type.auto.deduct], `Program::specialization_type`). Its lambdas' closure
  // types are the member template's (docs/design/closures.md).
  std::optional<Ex> early;
  if (types.has_placeholder(d.type) && !skip_initializer) {
    std::unique_ptr<sema::Braced> list;
    using Replay = Parser::TemplateArgumentReplay;
    const Parser::TemplateArgumentReplayScope replay(ps_, Replay::variable_initializer);
    const auto& owner = s_.world().entities.rec(c.entity);
    const sema::Sema::ClosureOwnerScope closures(
        s_, sema::Sema::ClosureOwner{partial ? *partial : s_.world().entities.reserve(e),
                                     owner.linkage == ast::Linkage::internal || Program::unnamed(p_->ns_of(k_))
                                         ? ast::Linkage::internal : ast::Linkage::external});
    if (ps_.is(Tk::l_brace) || !deduce_variable(d, list, early, /*pattern=*/true) || list) {
      if (ps_.is(Tk::l_brace)) s_.diag(ps_.pos(), Diag::not_supported, Tk::l_brace);
      return false;
    }
  }
  DeclAttributes combined_static_attrs = spec.attributes;
  combined_static_attrs.merge(d.attributes);
  {
    const QualType init_elem = types.innermost_array_element(d.type);
    if (combined_static_attrs.bad_init_priority ||
        (combined_static_attrs.init_priority &&
         !types.is_dependent(init_elem) && !types.has_placeholder(init_elem) && !types.is_class(init_elem))) {
      s_.diag(d.name_at, Diag::attributes_not_allowed);
      return false;
    }
  }
  sem.kind = ast::DeclKind::variable;
  sem.storage = ast::Storage::static_;
  sem.type = d.type;
  flags |= sema::decl_flag::template_;
  if (partial) flags |= sema::decl_flag::partial;
  // An initializer in the class is what each specialization is instantiated from.
  if (has_init) flags |= sema::decl_flag::definition;
  sem.flags = flags;
  sem.template_params = b_.seq(std::span<const ast::TemplateParamSema>(s_.template_scopes.back()));
  sem.constraints = partial ? partial_constraints_ : associated_constraints();
  sem.head_constraint = head_constraint_;
  e.type = d.type;
  e.constraints = constraints_fp_;
  // A partial specialization is its template's, and no member of its own ([temp.spec.partial]).
  sem.entity = partial ? *partial : s_.world().entities.entity(e);
  if (sem.entity != EntityId::none && combined_static_attrs.init_priority)
    p_->symbol_attrs_[std::to_underlying(sem.entity)].init_priority = combined_static_attrs.init_priority;
  if (!partial) s_.own.push_back({d.name, sem});
  p_->declared(sem, k_);
  Ex init;
  const u32 ordinal = u32(decls_.size());
  if (skip_initializer) {
    // Where the template's analysis found the initializer's end; without one, it was diagnosed.
    if (auto extent = p_->static_initializer(k_, ordinal)) ps_.seek(extent->end);
    else if (has_init) ps_.skip_to_semi();
    declarators_.push_back(s_.node(ast::Declarator{u32(decls_.size()), sema::Sema::at(init, d.begin), ConstId::none},
                                   d.begin, ps_.pos()));
    decls_.push_back(sem);
    return true;
  }
  if (early) {
    init = types.has_placeholder(d.type) ? *early
           : types.is_reference(d.type)  ? s_.convert(*early, d.type, early->begin)
                                         : s_.extended_aggregate(s_.convert(*early, d.type, early->begin));
  } else if (has_init) {
    using Replay = Parser::TemplateArgumentReplay;
    const Parser::TemplateArgumentReplayScope replay(ps_, Replay::variable_initializer);
    const sema::Sema::ClosureOwnerScope closures(s_, variable_closures(sem.entity, true));
    if (ps_.is(Tk::l_brace) || ps_.kind(1) == Tk::l_brace) {
      const auto form = ps_.accept(Tk::equal) ? sema::Construction::copy_list : sema::Construction::direct_list;
      auto list = ps_.braced_init_list();
      init = s_.list_init(d.type, *list, form, /*extend_reference=*/true);
    } else {
      ps_.bump();
      Ex x = ps_.assignment_expression();
      init = types.is_reference(d.type) ? s_.convert(x, d.type, x.begin)
                                        : s_.extended_aggregate(s_.convert(x, d.type, x.begin));
    }
  }
  if (has_init) p_->set_static_initializer(k_, ordinal, {ps_.index(), false});
  declarators_.push_back(s_.node(ast::Declarator{ordinal, sema::Sema::at(init, d.begin), ConstId::none},
                                 d.begin, ps_.pos()));
  decls_.push_back(sem);
  return !has_init || init.ok();
}

auto ItemAnalysis::variant_member(const parse::Declarator& d) -> bool {
  sema::Types& types = s_.types();
  if (types.is_reference(d.type)) {
    s_.diag(d.name_at, Diag::union_reference, d.name);
    return false;
  }
  // A named union, at namespace scope, nested in a class, or a member of a class template, or an
  // anonymous union ([class.union.general], [class.union.anon]); its special members follow from
  // its variant members either way. A variant's nontrivial copy or move deletes the union's (#2146).
  bool earlier = std::ranges::any_of(s_.own, [](const auto& o) { return o.sema.kind == ast::DeclKind::data_member; });
  for (u32 m : p_->items().items[it_->parent].members) {
    if (m == k_ || earlier) break;
    for (const ast::DeclSema& o : p_->world().ins.seqs.elements(earlier_sema(m).decls))
      earlier = earlier || o.kind == ast::DeclKind::data_member;
  }
  if (earlier && (ps_.is(Tk::equal) || ps_.is(Tk::l_brace))) {
    s_.diag(ps_.pos(), Diag::not_supported, Tk::equal);
    return false;
  }
  return true;
}

auto ItemAnalysis::member_declared(NameId n, std::optional<QualType> function, bool compare_parameters, bool is_static) -> bool {
  // Functions clash when they have the same type and are both templates with equivalent heads and
  // constraints, or both not templates ([temp.over.link]/4-6, [over.load]).
  auto clash = [&](const ast::DeclSema& d) {
    if (!function || d.kind != ast::DeclKind::function) return true;
    auto& types = s_.types();
    if (types.canonical(d.type) != types.canonical(*function)) {
      const auto previous = types.rec(d.type);
      const auto current = types.rec(*function);
      if (s_.ins().names.spelling(n) == lex::conversion_function_name) {
        // The conversion result and implicit object distinguish overloads.
        // Exception specifications do not distinguish overloads.
        if (types.canonical(previous.inner) != types.canonical(current.inner) ||
            previous.fn_cv != current.fn_cv)
          return false;
      } else {
        const bool ref_qualified = previous.fn_ref != ast::RefQual::none || current.fn_ref != ast::RefQual::none;
        const bool only_noexcept_differs = previous.fn_noexcept != current.fn_noexcept;
        const bool compare_object = !is_static && !(d.flags & sema::decl_flag::static_);
        if (!(compare_parameters || d.is_virtual || ref_qualified || only_noexcept_differs) ||
            !same_function_parameters(d.type, *function, false, compare_object))
          return false;
      }
      if (previous.fn_ref != current.fn_ref) {
        if (previous.fn_ref != ast::RefQual::none && current.fn_ref != ast::RefQual::none) return false;
        // GCC distinguishes the unqualified and ref-qualified implicit objects too.
        if (s_.compatibility() == ast::Compatibility::gcc && !is_static && !(d.flags & sema::decl_flag::static_))
          return false;
      }
    }
    bool templ = (d.flags & sema::decl_flag::template_) != 0;
    if (templ != member_template_) return false;
    const sema::EntityRec& e = p_->world().entities.rec(d.entity);
    // Non-template functions with different trailing requires-clauses do not correspond
    // ([basic.scope.scope]/4).
    if (!templ) return e.constraints == member_constraints_fp();
    return e.head == head_fp(s_.template_scopes.back()) && e.constraints == associated_constraints_fp();
  };
  // The members of an earlier anonymous union are declared in the class's scope too ([class.union.anon]/1).
  const auto in_union = [&](this const auto& self, QualType t) -> bool {
    const sema::ClassRec* u = s_.types().is_class(t) ? p_->classes().find(s_.types().class_of(t)) : nullptr;
    if (!u || !u->union_) return false;
    return std::ranges::any_of(u->fields, [&](const sema::FieldRec& f) {
      return f.name == n || (s_.ins().names.spelling(f.name).empty() && f.bit_width == 0 && self(f.type));
    });
  };
  const auto injects = [&](const ast::DeclSema& d) {
    return d.kind == ast::DeclKind::data_member && d.entity != EntityId::none && d.bit_width == 0 &&
           s_.ins().names.spelling(p_->world().entities.rec(d.entity).name).empty() && in_union(d.type);
  };
  for (const auto& o : s_.own)
    if ((o.name == n && clash(o.sema)) || injects(o.sema)) return true;
  for (u32 m : p_->items().items[it_->parent].members) {
    if (m == k_) break;
    const ast::ItemSema& ms = earlier(m);
    for (const ast::DeclSema& d : p_->world().ins.seqs.elements(ms.decls))
      // A class name can be hidden by a member of its name; a member class template's cannot
      // ([basic.scope.scope]/4, [temp.pre]/7).
      if ((d.entity != EntityId::none && (d.kind != ast::DeclKind::class_ || (d.flags & sema::decl_flag::template_)) &&
           p_->world().entities.rec(d.entity).name == n &&
           !p_->scoped_enumerator(d) && clash(d)) || injects(d))
        return true;
  }
  return false;
}

// [basic.stc.dynamic.allocation]/1, [basic.stc.dynamic.deallocation]/2: any other global allocation
// function returns `void*` and takes `size_t` first, and any other deallocation function returns
// `void` and takes `void*` first; a new-placement supplies the further parameters ([expr.new]).
// Deallocation stays nonthrowing. Shapes that only the reserved or tagged rules admit stay theirs:
// two parameters ending in `void*`, or a final `const std::nothrow_t&` without `noexcept`.
namespace {
bool placement_allocation_signature(sema::World& world, std::string_view name, QualType written) {
  const bool allocating = sema::is_allocating_name(name);
  if (!allocating && !sema::is_deallocation_name(name)) return false;
  auto& types = world.types;
  if (types.is_dependent(written)) return false;
  const sema::TypeRec fn = types.rec(types.canonical(written));
  if (fn.kind != sema::TypeKind::function || fn.linkage != LangLinkage::cxx || fn.fn_cv != sema::Cv::none ||
      fn.fn_ref != ast::RefQual::none || fn.params.size() < 2 || (!allocating && !fn.fn_noexcept))
    return false;
  const QualType void_type = types.builtin(sema::Builtin::void_);
  const QualType void_pointer = types.pointer(void_type);
  if (fn.inner != (allocating ? void_pointer : void_type) ||
      types.canonical(fn.params.front()) != (allocating ? types.builtin(world.target.size_type) : void_pointer))
    return false;
  if (fn.params.size() == 2 && !fn.variadic && types.canonical(fn.params.back()) == void_pointer) return false;
  const sema::TypeRec last = types.rec(types.canonical(fn.params.back()));
  if (!fn.fn_noexcept && last.kind == sema::TypeKind::reference && types.rec(last.inner).kind == sema::TypeKind::class_) {
    const sema::EntityRec& tag = world.entities.rec(types.rec(last.inner).entity);
    if (world.ins.names.spelling(tag.name) == "nothrow_t" && tag.scope != EntityId::none) {
      const sema::EntityRec& ns = world.entities.rec(tag.scope);
      if (ns.kind == sema::EntityKind::namespace_ && ns.scope == EntityId::none && world.ins.names.spelling(ns.name) == "std")
        return false;
    }
  }
  return true;
}
}  // namespace

auto ItemAnalysis::allocation_declaration_ok(const DeclSpec& spec, const parse::Declarator& d, LangLinkage lang, std::string_view name) -> bool {
  auto unsupported = [&] {
    s_.diag(d.name_at, Diag::allocation_declaration, d.name);
    return false;
  };
  // A class member's definition outside its class matches the member's declaration ([class.free]).
  if (d.function && d.qualified && !d.scope.ns) return true;
  if (!d.function || d.qualified || ns_entity() != EntityId::none || lang != LangLinkage::cxx ||
      explicit_ || spec.is_static || spec.is_typedef || spec.is_consteval || deleted_body() || !d.asm_label.empty())
    return unsupported();

  auto& world = s_.world();
  if (template_) {
    if (!sema::is_deallocation_name(name) || spec.is_constexpr) return unsupported();
    // [basic.stc.dynamic.deallocation]/3: neither the return type nor the first parameter
    // depends on a template parameter. Only the placement parameters may be dependent.
    const auto fn = s_.types().rec(s_.types().canonical(d.type));
    if (fn.params.size() < 2) {
      s_.diag(d.name_at, Diag::allocation_template_arity, d.name);
      return false;
    }
    const QualType result = s_.builtin(Builtin::void_);
    const QualType first = s_.types().pointer(result);
    if (fn.inner != result || fn.params.front() != first) {
      s_.diag(d.name_at, Diag::allocation_signature, d.name, result, first);
      return false;
    }
    return fn.fn_noexcept ? defaults_allowed(d.params, true, d.name) : unsupported();
  }
  if (world.matches_reserved_placement_function(name, d.type)) return defaults_allowed(d.params, true, d.name);
  if (world.matches_allocation_function(name, d.type)) {
    if (spec.is_inline || spec.is_constexpr) return unsupported();
    return defaults_allowed(d.params, true, d.name);
  }
  // [replacement.functions]/3: a replaceable function is not inline. Other placement functions
  // may be, but a constexpr one is not supported yet.
  if (spec.is_constexpr || (spec.is_inline && world.replaceable_allocation_function(name, d.type)))
    return unsupported();
  if (!world.matches_tagged_allocation_function(name, d.type, d.has_noexcept) &&
      !placement_allocation_signature(world, name, d.type))
    return unsupported();
  // [over.oper.general]/5 and [basic.stc.dynamic.allocation]/1: a tagged overload can use
  // ordinary default arguments, with the sole restriction on the allocation size parameter.
  if (sema::is_allocating_name(name) && !d.params.empty()) {
    const auto& first = d.params.front();
    if (first.default_arg != NodeId::none || first.default_tokens) {
      s_.diag(first.at, Diag::default_arg_not_allowed);
      return false;
    }
  }
  return true;
}

// [class.free]/1, /3: a class's allocation and deallocation functions are static members even
// when not declared so, with the signatures [basic.stc.dynamic.allocation]/1 and
// [basic.stc.dynamic.deallocation]/2 give any allocation or deallocation function. A dependent
// parameter or return type is checked by each specialization.
auto ItemAnalysis::member_allocation_ok(const DeclSpec& spec, const parse::Declarator& d, std::string_view name) -> bool {
  sema::Types& types = s_.types();
  if (!d.function || !d.asm_label.empty() || spec.is_typedef || spec.is_consteval) {
    s_.diag(d.name_at, Diag::allocation_declaration, d.name);
    return false;
  }
  const sema::TypeRec fn = types.rec(d.type);
  if (spec.virtual_at || d.explicit_object_at || fn.fn_cv != sema::Cv::none || fn.fn_ref != ast::RefQual::none) {
    s_.diag(d.name_at, Diag::allocation_member_static, d.name);
    return false;
  }
  if (member_template_ && fn.params.size() < 2) {
    s_.diag(d.name_at, Diag::allocation_template_arity, d.name);
    return false;
  }
  const bool allocating = sema::is_allocating_name(name);
  const QualType void_type = s_.builtin(sema::Builtin::void_);
  const QualType void_pointer = types.pointer(void_type);
  const QualType result = allocating ? void_pointer : void_type;
  // A destroying operator delete of class C takes a C* first ([basic.stc.dynamic.deallocation]/2).
  const bool destroying = !allocating && fn.params.size() >= 2 && destroying_tag(fn.params[1]);
  const QualType first = allocating    ? s_.builtin(s_.world().target.size_type)
                         : destroying ? types.pointer(types.class_type(s_.current_class))
                                      : void_pointer;
  auto matches = [&](QualType written, QualType wanted) {
    return types.is_dependent(written) || types.canonical(written) == types.canonical(wanted);
  };
  if (fn.params.empty() || !matches(fn.inner, result) || !matches(fn.params.front(), first)) {
    s_.diag(d.name_at, Diag::allocation_signature, d.name, result, first);
    return false;
  }
  // [basic.stc.dynamic.allocation]/1: the size parameter has no default argument.
  if (allocating && (d.params.front().default_arg != NodeId::none || d.params.front().default_tokens)) {
    s_.diag(d.params.front().at, Diag::default_arg_not_allowed);
    return false;
  }
  return true;
}

// `std::destroying_delete_t` ([new.syn]), which marks a destroying operator delete.
auto ItemAnalysis::destroying_tag(QualType t) -> bool {
  sema::Types& types = s_.types();
  const auto& world = s_.world();
  t = types.canonical(t);
  if (!types.is_class(t)) return false;
  const sema::EntityRec& tag = world.entities.rec(types.class_of(t));
  if (world.ins.names.spelling(tag.name) != "destroying_delete_t" || tag.scope == EntityId::none) return false;
  const sema::EntityRec& ns = world.entities.rec(tag.scope);
  return ns.kind == sema::EntityKind::namespace_ && ns.scope == EntityId::none && world.ins.names.spelling(ns.name) == "std";
}

auto ItemAnalysis::declare(const DeclSpec& spec, parse::Declarator d, LangLinkage lang, bool explicit_lang, bool is_function_def, bool ordinary_friend) -> bool {
  sema::Types& types = s_.types();
  const std::string_view name = s_.ins().names.spelling(d.name);
  // [dcl.fct]/6: an explicit object parameter only in a member function's declaration, which
  // outside its class is a qualified definition (`define_member`).
  if (d.explicit_object_at && (!d.qualified || d.scope.ns)) {
    s_.diag(*d.explicit_object_at, Diag::explicit_object_position);
    return false;
  }
  const bool allocation = sema::is_allocation_name(name);
  if (allocation ? !allocation_declaration_ok(spec, d, lang, name)
                 : !defaults_allowed(d.params, types.is_function(d.type) && !spec.is_typedef, d.name))
    return false;
  if (literal_operator_named(d.name) && !literal_operator_ok(spec, d, lang, template_)) return false;
  if (spec.is_typedef) {
    if (is_function_def) {  // [dcl.typedef]/1: a typedef declares no function definition
      s_.diag(spec.begin, Diag::typedef_definition);
      return false;
    }
    if (spec.attributes.has_any_init_priority() || d.attributes.has_any_init_priority()) {
      s_.diag(d.name_at, Diag::attributes_not_allowed);
      return false;
    }
    if (d.qualified || d.unknown_bound) {  // [dcl.typedef]; arrays of unknown bound are not supported yet
      if (d.qualified) s_.diag(d.name_at, Diag::conflicting_declaration, d.name);
      else s_.diag(d.name_at, Diag::not_supported, Tk::l_square);
      return false;
    }
    return declare_alias(d.name, d.name_at, d.type);
  }
  sema::Sema::ImmediateReferenceScope references(
      s_, (spec.is_constexpr || spec.is_constinit) && !types.is_function(d.type),
      /*trial=*/!types.is_function(d.type));
  u32 ord = static_cast<u32>(decls_.size());
  // [dcl.link]: a single declaration is treated as `extern` for name linkage and definition.
  const bool effective_extern = spec.is_extern || single_linkage_spec_;
  // `T a[] = {…}`: the bound from the list ([dcl.array]/8), parsed here and used below.
  std::unique_ptr<sema::Braced> early;
  const bool fn = types.is_function(d.type);
  const auto module = explicit_lang ? std::string_view{} : p_->module_name(k_);
  const auto named_module = module.empty() ? std::optional<NameId>{} : std::optional{s_.ins().names.intern(module)};
  const bool exported = p_->is_module_interface(k_) && p_->exported(k_);
  if (named_module && fn && name == "main" && ns_entity() == EntityId::none) {
    s_.diag(d.name_at, Diag::module_main);
    return false;
  }
  // [dcl.type.class.deduct]/3: a deduced class type is no function's return type or parameter.
  if (fn && types.deduced_class_in(types.rec(d.type).inner) != EntityId::none) {
    s_.diag(d.name_at, Diag::class_deduction_context,
            s_.world().entities.rec(types.deduced_class_in(types.rec(d.type).inner)).name);
    return false;
  }
  // [basic.link]/3–4: static, certain const declarations, and names in unnamed namespaces.
  const auto has_internal_linkage = [&] {
    return spec.is_static || Program::unnamed(p_->ns_of(k_)) ||
           (!fn && sema::Types::is_const(d.type) && !effective_extern && !spec.is_inline &&
            !template_ && !explicit_ && !p_->is_module_interface(k_) && !p_->is_module_partition(k_));
  };
  if (exported && has_internal_linkage()) {
    s_.diag(d.name_at, Diag::module_export_internal);
    return false;
  }
  const auto redeclaration_attachment_ok = [&](const ast::DeclSema& prior) {
    if (s_.world().entities.rec(prior.entity).named_module == named_module)
      return true;
    s_.diag(d.name_at, Diag::module_attachment_conflict, d.name);
    return false;
  };
  const auto export_redeclaration_ok = [&](const ast::DeclSema& prior) {
    if (!exported) return true;
    if (prior.linkage == ast::Linkage::internal) {
      s_.diag(d.name_at, Diag::module_export_internal);
      return false;
    }
    if (prior.linkage == ast::Linkage::module) {
      s_.diag(d.name_at, Diag::module_export_redeclaration, d.name);
      return false;
    }
    if (s_.compatibility() != ast::Compatibility::spec) return true;
    // [module.interface]/6 and CWG 2990 require the introducing declaration to be exported.
    const auto declarations = p_->decls_.find(std::to_underlying(prior.entity));
    if (declarations != p_->decls_.end() &&
        std::ranges::any_of(declarations->second, [&](const auto& entry) {
          return entry.first <= k_ && p_->is_module_interface(entry.first) && p_->exported(entry.first);
        }))
      return true;
    s_.diag(d.name_at, Diag::module_export_after_unexported, d.name);
    return false;
  };
  const auto declaration_entity = [&](sema::EntityKind kind, QualType type, ast::Linkage linkage, sema::Fp128 head) {
    sema::EntityRec record{kind, d.name, type, lang, linkage,
        {p_->id(k_), ast::make_decl_ord(ast::DeclClass::syntactic, ord)},
        lang == LangLinkage::c ? EntityId::none : ns_entity()};
    record.head = head;
    record.constraints = constraints_fp_;
    record.named_module = named_module;
    return record;
  };
  // What owns the closure types of the initializer's lambdas, where the initializer is read before
  // the variable is declared: an identity needs no type (docs/design/closures.md, decision 3). A
  // variable template's and a specialization's are theirs. Where the final identity differs (a const
  // array without a bound, a deduced const type, an explicit specialization), the closure keeps
  // this one, with internal linkage.
  const auto initializer_owner = [&]() -> std::optional<sema::Sema::ClosureOwner> {
    if (fn) return {};
    if (var_) return variable_closures(var_->spec, true);
    if (d.qualified || d.name == s_.no_name()) return {};
    // A partial specialization's are its definition's only.
    if (template_ && d.template_args) return constraint_owner();
    const bool internal = explicit_ || has_internal_linkage() || (spec.is_constexpr && !effective_extern && !spec.is_inline && !template_);
    const auto linkage = internal ? ast::Linkage::internal : ast::Linkage::external;
    const auto record = template_
        ? declaration_entity(sema::EntityKind::variable_template, d.type, linkage, head_fp(s_.template_scopes.front()))
        : declaration_entity(sema::EntityKind::variable, d.type, linkage, head_fp({}));
    const bool shared = linkage == ast::Linkage::external && (spec.is_inline || template_);
    return sema::Sema::ClosureOwner{s_.world().entities.reserve(record),
                                    shared ? ast::Linkage::external : ast::Linkage::internal};
  };
  if (d.unknown_bound && ps_.is(Tk::equal) && ps_.kind(1) == Tk::string_lit) {
    // `char s[] = "…"`: the bound from the literal, null included ([dcl.init.string]/1); the
    // initialization below checks the element type.
    const u64 n = ps_.literal_at(1).units.size() + 1;
    if (!s_.valid_array_extent(d.type, n, d.name_at)) return false;
    d.type = types.array(d.type, n);
  } else if (d.unknown_bound && !(ps_.is(Tk::l_brace) || (ps_.is(Tk::equal) && ps_.kind(1) == Tk::l_brace))) {
    // `extern T a[];`: an incomplete type ([dcl.array]/6); a definition needs a bound.
    d.type = types.array_unknown(d.type);
    if (!effective_extern) {
      s_.diag(d.name_at, Diag::incomplete_type, d.type);
      return false;
    }
  } else if (d.unknown_bound) {
    ps_.accept(Tk::equal);
    const bool replay = template_ && !var_ && !explicit_ && !d.qualified && !d.template_args &&
                        types.is_scalar(d.type) && !types.is_dependent(d.type) && !types.has_placeholder(d.type) &&
                        fixed_scalar_array_initializer(name);
    using Replay = Parser::TemplateArgumentReplay;
    const Parser::TemplateArgumentReplayScope initializer(ps_, replay ? Replay::variable_initializer : Replay::none);
    const sema::Sema::ClosureOwnerScope closures(s_, initializer_owner());
    early = ps_.braced_init_list();
    u64 n = s_.deduce_bound(d.type, *early);
    if (n == 0) {
      s_.diag(early->begin, Diag::bound_not_constant);
      return false;
    }
    if (!s_.valid_array_extent(d.type, n, d.name_at)) return false;
    d.type = types.array(d.type, n);
  }
  if (!fn && spec.is_constexpr) d.type = types.add_cv(d.type, sema::Cv::const_);  // [dcl.constexpr]
  // Use of a placeholder's own name in a lambda that begins its initializer ([dcl.spec.auto.general]).
  if (!fn && types.kind(d.type) == sema::TypeKind::placeholder && !template_ && !var_ && !explicit_ &&
      !d.qualified && d.name != s_.no_name() && (ps_.is(Tk::equal) || ps_.is(Tk::l_brace))) {
    u32 start = 1;
    while (ps_.kind(start) == Tk::l_paren) ++start;
    if (ps_.kind(start) == Tk::l_square && ps_.kind(start + 1) != Tk::l_square)
      s_.namespace_lambda = sema::Sema::NamespaceLambda{ns_entity(), d.name};
  }
  // A variable template retains its initializer's pattern ([temp.res]). The placeholder path
  // reads the initializer before publishing the declaration ([dcl.type.auto.deduct]).
  const bool pattern = template_ && !var_ && !fn;
  using Replay = Parser::TemplateArgumentReplay;
  const Parser::TemplateArgumentReplayScope initializer(ps_, (pattern || var_) && !(d.qualified && d.scope.type)
      ? Replay::variable_initializer : Replay::none);
  AtItem::RestoreTypeTraitPattern restore{q_};
  q_.retain_type_trait_pattern = pattern;
  std::optional<Ex> early_expr;
  if (!fn && types.has_placeholder(d.type)) {
    const sema::Sema::ClosureOwnerScope closures(s_, initializer_owner());
    const bool deduced = deduce_variable(d, early, early_expr, pattern);
    s_.namespace_lambda.reset();
    if (!deduced) return false;
  }
  ast::DeclSema sem{};
  sem.kind = fn ? ast::DeclKind::function : ast::DeclKind::variable;
  sem.type = d.type;
  sem.has_written_noexcept = fn && d.has_noexcept;
  sem.has_trailing_return = fn && d.trailing_return;
  sem.storage = spec.is_static ? ast::Storage::static_ : spec.is_extern ? ast::Storage::extern_ : ast::Storage::none;
  sem.linkage = has_internal_linkage() ? ast::Linkage::internal
      : named_module && !exported ? ast::Linkage::module : ast::Linkage::external;
  sem.access = ast::Access::none;
  sem.constraint = NodeId::none;
  sem.constraints = ast::ConstId::none;
  sem.contracts = NodeId::none;
  sem.attributes = b_.seq(std::span<const NodeId>{});
  sem.template_params = b_.seq(std::span<const ast::TemplateParamSema>{});
  u16 flags = ordinary_friend ? sema::decl_flag::friend_ : 0;
  if (spec.is_inline || (ordinary_friend && is_function_def)) flags |= sema::decl_flag::inline_;
  if (spec.is_constexpr) flags |= sema::decl_flag::constexpr_;
  if (spec.is_constinit && fn) {
    s_.diag(spec.begin, Diag::constinit_function);  // [dcl.constinit]/1
    return false;
  }
  if (spec.is_consteval && !fn) {
    s_.diag(spec.begin, Diag::consteval_not_function);  // [dcl.constexpr]/1
    return false;
  }
  // [dcl.constexpr]/1: a constexpr or consteval function is inline; a constexpr variable const.
  if (fn && (spec.is_constexpr || spec.is_consteval)) flags |= sema::decl_flag::inline_;
  if (spec.is_consteval) flags |= sema::decl_flag::consteval_;

  // A deleted definition ([dcl.fct.def.delete]): `= delete`, which the splitter takes for the
  // function's body.
  bool deleted = fn && deleted_body();
  if (deleted) is_function_def = true;
  if (deleted) flags |= sema::decl_flag::deleted;
  bool has_init = !deleted && (early || early_expr || early_args_ || ps_.is(Tk::equal) || ps_.is(Tk::l_brace) ||
                               (!fn && ps_.is(Tk::l_paren)));
  bool definition = fn ? is_function_def || deleted : !(effective_extern && !has_init);
  if (!fn) {
    if ((definition || s_.compatibility() == ast::Compatibility::clang) && !s_.require_concrete_object(d.type, d.name_at))
      return false;
    if (definition && (!s_.require_supported_virtual_layout(d.type, d.name_at) ||
                       !s_.require_valid_object_layout(d.type, d.name_at))) return false;
  }
  if (!attach_function_annotations(sem, spec, d, fn && !template_ && !explicit_)) return false;
  if (definition) flags |= sema::decl_flag::definition;
  const bool reference = types.is_reference(d.type);
  const bool ordinary_reference = reference && !types.is_function(types.referee(d.type)) &&
                                  !(d.qualified && d.scope.type) && !template_ && !var_ && !explicit_;
  if (!fn && types.is_void(d.type)) {
    s_.diag(d.name_at, Diag::void_variable, d.name);
    return false;
  }
  if (!fn && !spec.anonymous_union_variable && p_->world().ins.names.spelling(d.name) == "main") {
    s_.diag(d.name_at, Diag::main_not_function);  // [basic.start.main]/3
    return false;
  }

  // `template<class T> int X<T>::n = 5;`: the definition of a class template's static data member.
  bool static_member_definition = false;
  if (var_) {
    // A variable template specialization's instantiation: its own entity, whose template the
    // definition declared and checked ([temp.inst]/7).
    sem.entity = var_->spec;
    sem.flags = flags;
    sem.params = b_.seq(std::span<const ast::ParamSema>{});
    if (var_->member) {
      // A class template specialization's static data member: the class's instantiation declared
      // it; the rest of the declarator is in the class's scope ([basic.scope.class]).
      constexpr u16 kept = sema::decl_flag::member | sema::decl_flag::static_ | sema::decl_flag::constexpr_;
      sem.flags = u16((sem.flags & ~kept) | (var_->member->flags & kept));
      sem.linkage = var_->member->linkage;
      sem.storage = var_->member->storage;
      s_.current_class = s_.world().entities.rec(sem.entity).scope;
      s_.settle_type_access(sem.entity);
    }
  } else if (explicit_) {
    if (!explicit_declaration(spec, d, sem, flags, fn, definition, has_init)) return false;
  } else if (template_ && d.template_args) {
    if (!partial_variable(d, sem, flags, fn)) return false;
  } else {
    // [temp.pre]/7: a class template's name names nothing else in its scope.
    if (!d.qualified)
      for (DeclId p : q_.visible_decls(d.name))
        if (auto ds = p_->decl_sema(p); ds && ds->kind == ast::DeclKind::class_ && (ds->flags & sema::decl_flag::template_) &&
                                        same_scope(*ds)) {
          s_.diag(d.name_at, Diag::conflicting_declaration, d.name);
          return false;
        }
    // Earlier declarations of the name: in this item, then before it ([basic.link], [dcl.fct]). A
    // qualified name redeclares a member of its class instead.
    std::vector<ast::DeclSema> prior, interned_prior;  // the latter found by lookup, not this item's own
    std::vector<ast::ParamSema> params;
    // A class and a variable or function may share a name; the class is hidden
    // ([basic.scope.scope]/4, [basic.scope.hiding]/2), so it is not an earlier declaration.
    if (!d.qualified) {
      auto candidates = ordinary_friend ? p_->declared_in(name, p_->ns_of(k_), k_, false, /*inhabit=*/true)
                                        : q_.visible_decls(d.name);
      if (ordinary_friend || p_->in_global_scope(k_)) {
        auto hidden = p_->hidden_friends_before(name, k_);
        if (!hidden.empty()) {
          candidates.insert(candidates.end(), hidden.begin(), hidden.end());
          std::ranges::sort(candidates, {}, [&](DeclId decl) {
            return std::pair{p_->index(decl.item), ast::number_of(decl.ord)};
          });
        }
      }
      for (DeclId p : candidates) {
        auto ds = p_->decl_sema(p);
        if (!ds || ds->entity == EntityId::none || ds->kind == ast::DeclKind::class_ ||
            ds->kind == ast::DeclKind::namespace_ || ds->kind == ast::DeclKind::enum_)
          continue;
        const bool ordinary_function = fn && !template_ && ds->kind == ast::DeclKind::function;
        const bool prior_c = ds->flags & sema::decl_flag::lang_c;
        // C-linkage function identities are shared across namespaces ([dcl.link]). For a
        // redeclaration in the same target scope, use the declaration's namespace ([basic.link]).
        const bool same_target = ordinary_function && prior_c
            ? p_->ns_of(p_->index(p.item)) == p_->ns_of(k_)
            : same_scope(*ds);
        if (!same_target && (lang != LangLinkage::c || ds->kind == ast::DeclKind::enumerator || (ordinary_function && !prior_c)))
          continue;
        prior.push_back(*ds);
        interned_prior.push_back(*ds);
      }
      for (const auto& o : s_.own)
        if (o.name == d.name && o.sema.kind != ast::DeclKind::class_) prior.push_back(o.sema);
      if (!spec.anonymous_union_variable &&
          clashes_with_using(d.name, d.name_at, fn ? ast::DeclKind::function : ast::DeclKind::variable)) return false;
    }
    if (fn && !d.qualified && !operator_function_ok(d)) return false;
    if (fn) {
      const sema::TypeRec& r = types.rec(d.type);
      LangLinkage type_linkage = r.linkage;
      if (!explicit_lang && !template_) {
        // [dcl.link]/6: the name and the function type inherit independently.
        for (const auto& earlier : prior | std::views::reverse) {
          if (earlier.kind != ast::DeclKind::function || (earlier.flags & sema::decl_flag::template_) ||
              !same_function_parameters(earlier.type, d.type))
            continue;
          if (earlier.flags & sema::decl_flag::lang_c) lang = LangLinkage::c;
          type_linkage = types.rec(earlier.type).linkage;
          break;
        }
      }
      if (ordinary_friend && is_function_def && lang == LangLinkage::c) {
        s_.diag(d.name_at, Diag::friend_c_linkage);
        return false;
      }
      if (r.fn_cv != sema::Cv::none && !d.qualified) {
        s_.diag(d.name_at, Diag::cv_on_non_member);  // [dcl.fct]/6
        return false;
      }
      std::vector<QualType> ps = r.params;
      sem.type = types.function(r.inner, ps, r.variadic, type_linkage, r.fn_cv, r.fn_ref, r.fn_noexcept);
      if (lang == LangLinkage::c) flags |= sema::decl_flag::lang_c;
      if (r.variadic) flags |= sema::decl_flag::variadic;
      for (const parse::Param& p : d.params) params.push_back({EntityId::none, p.type, p.name, p.default_arg, p.element ? sema::param_flag::pack_element : u16(0)});
      sem.params = b_.seq(std::span<const ast::ParamSema>(params));
    } else {
      sem.params = b_.seq(std::span<const ast::ParamSema>{});
    }
    // `template<class T> R X<T>::f(…) {…}`: a member of the class template X defined outside it
    // ([temp.mem.func]), not a template of its own; the head is its body's. The qualifier names
    // the current instantiation: X's own parameters, in order, as its arguments ([temp.dep.type]).
    bool class_member = false;
    // `template<int P> template<class E> R L<P>::mapping<E>::f()`: a member of a member class
    // template of a class template, defined outside both; the heads are the classes', outermost
    // first, and a third is a member template's own ([temp.mem]/1).
    const EntityId enclosing_template = [&] {
      if (!two_heads_ || second_head_invented_ || !d.qualified || !d.scope.type || !s_.types().is_class(*d.scope.type))
        return EntityId::none;
      const sema::EntityRec& c = s_.world().entities.rec(s_.types().class_of(*d.scope.type));
      if (c.templ == EntityId::none) return EntityId::none;
      const EntityId outer = s_.world().entities.rec(c.templ).scope;
      if (outer == EntityId::none || s_.world().entities.rec(outer).kind != sema::EntityKind::class_ ||
          s_.world().entities.rec(outer).templ == EntityId::none)
        return EntityId::none;
      return outer;
    }();
    if (enclosing_template != EntityId::none && s_.template_scopes.size() == 2) member_template_ = false;
    // [temp.mem]/1: two heads only before a member template of a class template.
    // A static data member template's definition (#256) is one such member template too.
    if (two_heads_ && enclosing_template == EntityId::none &&
        !(d.qualified && d.scope.type && s_.types().is_class(*d.scope.type) &&
          s_.world().entities.rec(s_.types().class_of(*d.scope.type)).templ != EntityId::none &&
          (fn || s_.member_variable_template(s_.types().class_of(*d.scope.type), d.name)))) {
      s_.diag(d.name_at, Diag::extraneous_template_head);
      return false;
    }
    if (template_ && d.qualified && d.scope.type && s_.types().is_class(*d.scope.type)) {
      const sema::EntityRec& c = s_.world().entities.rec(s_.types().class_of(*d.scope.type));
      if (c.templ == EntityId::none) {
        // `template<class T> R S::f(T)` or `template<class T> T S::v = …`: a member template of
        // a class defined outside it ([temp.mem]).
        member_template_ = true;
      } else {
        // The class's own head: the innermost one that is not a member template's.
        const std::size_t level = enclosing_template != EntityId::none ? 1 : 0;
        const std::vector<ast::TemplateParamSema>& head = s_.template_scopes[level];
        bool current = c.args == s_.templates().own_args(head);
        // Its enclosing class is the current instantiation of the outermost head ([temp.dep.type]/1).
        if (enclosing_template != EntityId::none)
          current = current && p_->primary_current_instantiation(enclosing_template) &&
                    s_.world().entities.rec(enclosing_template).args == s_.templates().own_args(s_.template_scopes.front());
        // Or a partial specialization's pattern, whose members are its own ([temp.spec.partial.member]).
        if (!current && !p_->partial_pattern(s_.types().class_of(*d.scope.type), k_)) {
          s_.diag(d.qualifier_at, Diag::template_args_mismatch, c.name);
          return false;
        }
        // A static data member's definition is instantiated for each specialization that uses
        // it (`Program::variable_instance`, [temp.static]).
        static_member_definition = !fn;
      }
      class_member = true;
    }
    // A member's definition repeats its trailing requires-clause ([temp.over.link]/6).
    if (class_member && fn && !member_requires_clause(d.params)) return false;
    if (class_member && fn && !member_template_) {
      sem.constraints = trailing_requires_;
      sem.trailing_constraint = trailing_constraint_;
    }
    if (member_template_ && class_member) {
      // A member template's definition: its own head, the innermost ([temp.mem]/1), and its
      // declaration's associated constraints ([temp.over.link]/6).
      sem.template_params = b_.seq(std::span<const ast::TemplateParamSema>(s_.template_scopes.back()));
      flags |= sema::decl_flag::template_;
      if (fn) {
        sem.constraints = associated_constraints();
        sem.head_constraint = head_constraint_;
        sem.trailing_constraint = trailing_constraint_;
      }
      class_member = true;
    } else if (class_member) {
      // The class's head; the outer ones are the item's enclosing heads (`set_outer_heads`).
      sem.template_params = b_.seq(std::span<const ast::TemplateParamSema>(s_.template_scopes.back()));
    } else if (template_) {
      // [temp.local]/6: neither the template nor its parameters may take a parameter's name.
      if (s_.declared_template_param(d.name)) {
        s_.diag(d.name_at, Diag::redeclared_local, d.name);
        return false;
      }
      for (const parse::Param& prm : d.params)
        if (prm.name != s_.no_name() && s_.declared_template_param(prm.name)) {
          s_.diag(prm.at, Diag::redeclared_local, prm.name);
          return false;
        }
      sem.template_params = b_.seq(std::span<const ast::TemplateParamSema>(s_.template_scopes.front()));
      flags |= sema::decl_flag::template_;
      if (fn) trailing_requires_clause(d.params);
      sem.constraints = associated_constraints();
      sem.head_constraint = head_constraint_;
      sem.trailing_constraint = trailing_constraint_;
      // [temp.param]: a variable template's pack is last; a function template's is followed only
      // by parameters with a default or deduced from its parameter-type-list.
      const std::vector<ast::TemplateParamSema>& head = s_.template_scopes.front();
      if (!fn && !pack_last(head)) {
        s_.diag(0, Diag::pack_not_last);
        return false;
      }
      // A function parameter pack that is not last is not supported yet (#88).
      if (fn) {
        const std::vector<QualType>& ps = types.rec(sem.type).params;
        for (std::size_t i = 0; i + 1 < ps.size(); ++i)
          if (types.kind(ps[i]) == sema::TypeKind::pack_expansion) {
            s_.diag(d.name_at, Diag::not_supported, Tk::ellipsis);
            return false;
          }
      }
      if (fn && s_.compatibility() == ast::Compatibility::spec) {
        std::vector<std::pair<u16, u16>> deduced;
        for (QualType p : types.rec(sem.type).params) s_.templates().params_in(p, deduced);
        bool after_pack = false;
        for (const ast::TemplateParamSema& p : head) {
          if (after_pack && !p.has_default && !std::ranges::contains(deduced, std::pair(p.depth, p.index))) {
            s_.diag(0, Diag::pack_not_last);
            return false;
          }
          after_pack = after_pack || p.pack;
        }
      }
    }
    sema::Fp128 head = class_member ? sema::Fp128{} : head_fp(p_->world().ins.seqs.elements(sem.template_params));
    sem.flags = flags;
    // [over.load]: functions whose parameter lists differ are overloads, not redeclarations (C
    // language linkage aside, [dcl.link]).
    if (fn)
      std::erase_if(prior, [&](const ast::DeclSema& p) {
        if (p.kind != ast::DeclKind::function) return false;
        const bool prior_c = p.flags & sema::decl_flag::lang_c;
        if (prior_c && lang == LangLinkage::c) return false;  // [dcl.link]/7
        // A template and a function, or templates whose heads differ, are overloads ([temp.over.link]).
        if ((p.flags & sema::decl_flag::template_) != (flags & sema::decl_flag::template_) ||
            head_fp(p_->world().ins.seqs.elements(p.template_params)) != head ||
            s_.world().entities.rec(p.entity).constraints != constraints_fp_)
          return true;
        if (prior_c || lang == LangLinkage::c) return !same_function_parameters(p.type, sem.type);
        sema::TypeRec a = types.rec(p.type), c = types.rec(sem.type);
        // A function template's return type is part of its signature ([defns.signature.templ]).
        if ((flags & sema::decl_flag::template_) && types.canonical(a.inner) != types.canonical(c.inner)) return true;
        auto canon = [&](std::vector<QualType> v) {
          for (QualType& q : v) q = types.canonical(q);
          return v;
        };
        return canon(a.params) != canon(c.params) || a.variadic != c.variadic || a.fn_cv != c.fn_cv;
      });

    if (d.qualified) {
      if (d.scope.ns) {
        if (!define_namespace_member(d, sem, fn, definition, ord, explicit_lang)) return false;
        if (!redeclaration_attachment_ok(sem) || !export_redeclaration_ok(sem))
          return false;
        // `R N::f(…)`: the namespace's earlier declarations' default arguments ([dcl.fct.default]/4).
        if (fn) {
          if (!merge_defaults(params, q_.namespace_members(*d.scope.ns, d.name), sem.entity, d)) return false;
          sem.params = b_.seq(std::span<const ast::ParamSema>(params));
        }
      } else {
        if (!define_member(spec, d, sem, fn, definition, has_init)) return false;
        if (fn && std::ranges::any_of(params, [](const ast::ParamSema& param) { return param.default_arg != NodeId::none; })) {
          // [dcl.fct.default]/6: the definition adds defaults to those of its class declaration.
          const auto& entities = s_.world().entities;
          const EntityId cls = entities.rec(sem.entity).scope;
          const auto* record = p_->classes_.find(cls);
          const auto member = std::ranges::find(record->members, sem.entity, &sema::MemberDeclRec::entity);
          // [temp.expl.spec]: an explicit class specialization defines its members like an
          // ordinary class. GCC still rejects defaults added by those definitions (#354).
          const bool ordinary_class = entities.rec(cls).templ == EntityId::none ||
              (s_.compatibility() != ast::Compatibility::gcc && p_->explicitly_specialized(cls, k_));
          const bool can_add_defaults = !template_ && !member->is_template && ordinary_class;
          for (std::size_t i = 0; i < params.size(); ++i) {
            const NodeId earlier = i < member->defaults.size() ? member->defaults[i] : NodeId::none;
            if (params[i].default_arg != NodeId::none) {
              if (earlier != NodeId::none || !can_add_defaults) {
                s_.diag(d.params[i].at, earlier != NodeId::none ? Diag::default_arg_redefined : Diag::default_arg_not_allowed);
                return false;
              }
            } else if (earlier != NodeId::none) {
              params[i].default_arg = b_.adopt(earlier);
            }
          }
          if (!defaults_trail(params, d.params, d.name_at)) return false;
          sem.params = b_.seq(std::span<const ast::ParamSema>(params));
        }
      }
      // The rest of the declarator, its initializer included, is in the class's scope
      // ([basic.scope.class]).
      s_.current_class = s_.world().entities.rec(sem.entity).scope;
      s_.settle_type_access(sem.entity);
    } else if (!prior.empty()) {
      const ast::DeclSema& p = prior.back();
      if ((p.kind == ast::DeclKind::function) != fn || p.kind == ast::DeclKind::type_alias || p.kind == ast::DeclKind::enumerator ||
          p.anonymous_union_object != EntityId::none) {
        s_.diag(d.name_at, Diag::conflicting_declaration, d.name);
        return false;
      }
      if (fn && explicit_lang && ((p.flags ^ sem.flags) & sema::decl_flag::lang_c)) {
        s_.diag(d.name_at, Diag::linkage_conflict, d.name);
        return false;
      }
      if (!redeclaration_attachment_ok(p)) return false;
      const bool canonical_match = fn && (allocation || ordinary_friend ||
                                          (p.flags & (sema::decl_flag::friend_ | sema::decl_flag::lang_c)) ||
                                          lang == LangLinkage::c);
      const QualType prior_type = canonical_match ? types.canonical(p.type) : p.type;
      const QualType current_type = canonical_match ? types.canonical(sem.type) : sem.type;
      if (fn && prior_type != current_type) {
        const sema::TypeRec& a = types.rec(prior_type);
        const sema::TypeRec& c = types.rec(current_type);
        if (a.params == c.params && a.variadic == c.variadic && a.inner == c.inner &&
            a.fn_noexcept == c.fn_noexcept)
          s_.diag(d.name_at, Diag::linkage_conflict, d.name);
        else if (a.params == c.params && a.variadic == c.variadic) {
          const auto before = a.inner;
          const auto after = c.inner;
          if (types.canonical(before) != types.canonical(after))
            conflicting_type(Diag::conflicting_function_return, d.name_at, d.name, p, sem.type);
          else
            s_.diag(d.name_at, Diag::conflicting_declaration, d.name);
        }
        else
          s_.diag(d.name_at, Diag::overload_not_supported, d.name);
        return false;
      }
      // [basic.link]/11: the same type, cv included, except that an array's bound may be
      // given by one declaration and not another.
      if (!fn && p.type != sem.type && types.differs_only_by_missing_array_bound(p.type, sem.type)) {
        if (types.rec(sem.type).bound_value == ConstId::none) sem.type = p.type;  // the bound known before
      } else if (!fn && p.type != sem.type) {
        conflicting_type(Diag::conflicting_object_type, d.name_at, d.name, p, sem.type);
        return false;
      }
      // [dcl.stc]: a later declaration may not give internal linkage to a name with external.
      if (spec.is_static && p.linkage != ast::Linkage::internal) {
        s_.diag(d.name_at, Diag::conflicting_declaration, d.name);
        return false;
      }
      if (!export_redeclaration_ok(p)) return false;
      sem.linkage = p.linkage;
      // [dcl.constexpr]/1: every declaration of a function says constexpr, or consteval, or neither.
      if (fn && (p.flags & sema::decl_flag::consteval_) != (flags & sema::decl_flag::consteval_)) {
        s_.diag(d.name_at, Diag::consteval_redeclared, d.name);
        return false;
      }
      if (fn && (p.flags & sema::decl_flag::constexpr_) != (flags & sema::decl_flag::constexpr_)) {
        s_.diag(d.name_at, Diag::constexpr_redeclared, d.name);
        return false;
      }
      if (definition && (std::ranges::any_of(prior, [](const ast::DeclSema& o) { return o.flags & sema::decl_flag::definition; }) ||
                         p_->has_imported_definition(p.entity, k_))) {
        s_.diag(d.name_at, Diag::redefinition, d.name);
        return false;
      }
      sem.entity = p.entity;
      if (fn && !merge_defaults(params, interned_prior, sem.entity, d)) return false;
      if (fn) sem.params = b_.seq(std::span<const ast::ParamSema>(params));
    } else {
      if (fn && !defaults_trail(params, d.params, d.name_at)) return false;
      // A function with C language linkage is one function in whichever namespace ([dcl.link]).
      const auto kind = template_ ? (fn ? sema::EntityKind::function_template : sema::EntityKind::variable_template)
                                  : (fn ? sema::EntityKind::function : sema::EntityKind::variable);
      sem.entity = s_.world().entities.entity(declaration_entity(kind, sem.type, sem.linkage, head));
    }
    s_.settle_type_access(sem.entity);
    // A function template's dependent exception specification, replayed for each specialization
    // when it is needed ([except.spec]/13).
    if (fn && template_ && (d.noexcept_tokens || (d.has_noexcept && !d.noexcept_condition)) &&
        p_->member_exceptions_.emplace(sem.entity, Program::MemberException{k_, d.noexcept_tokens}).second &&
        d.noexcept_tokens)
      p_->check_function_exception_pattern(sem.entity, s_.template_scopes.front(), params, k_, s_);
    // Its trailing return type, read again for a specialization whose substitution cannot form
    // it (#1884).
    if (fn && template_ && d.trailing_tokens)
      p_->trailing_returns_.emplace(sem.entity, Program::TrailingReturn{k_, *d.trailing_tokens, d.trailing_has_lambda});
    if (fn) {  // for a later declarator of this declaration (`merge_defaults`)
      std::vector<NodeId>& own = s_.own_function_defaults[sem.entity];
      own.clear();
      for (const ast::ParamSema& p : params) own.push_back(p.default_arg);
    }

  }
  if (fn && !template_ && !explicit_ && !ordinary_friend && (!d.qualified || d.scope.ns) && p_->in_global_scope(k_) &&
      !p_->source_imports().empty() && s_.compatibility() != ast::Compatibility::gcc) {
    // [namespace.udecl]/10: a reachable function introduced by an imported using-declaration
    // can conflict with a declaration in the binding scope that denotes another entity.
    const auto scope = d.qualified ? p_->namespace_path(*d.scope.ns) : p_->ns_of(k_);
    const bool clang = s_.compatibility() == ast::Compatibility::clang;
    // Qualified lookup has already selected the direct member that Clang prefers over using
    // bindings here, even when the import exposing that member comes later.
    const bool clang_direct_definition = clang && definition && d.qualified &&
                                         p_->world().entities.rec(sem.entity).scope == *d.scope.ns;
    for (DeclId prior : p_->used_in(p_->world().ins.names.spelling(d.name), scope, k_)) {
      const auto* binding = p_->imported_binding(prior);
      if (binding && binding->using_binding && binding->declaration.entity != sem.entity &&
          same_function_parameters(binding->declaration.type, sem.type)) {
        if (clang_direct_definition || (clang && p_->declaration(sem.entity, p_->index(prior.item))))
          continue;
        s_.diag(d.name_at, Diag::conflicting_declaration, d.name);
        return false;
      }
    }
  }
  // [dcl.link]/7: a function with C language linkage can have declarations in distinct
  // namespaces. Apply [basic.def.odr] to their shared entity before publishing the definition.
  if (fn && definition && sem.linkage == ast::Linkage::external &&
      (sem.flags & (sema::decl_flag::lang_c | sema::decl_flag::member | sema::decl_flag::template_)) ==
          sema::decl_flag::lang_c && s_.compatibility() != ast::Compatibility::gcc &&
      p_->function_defined_before(sem.entity, k_)) {
    s_.diag(d.name_at, Diag::redefinition, d.name);
    return false;
  }
  if (fn && p_->world().ins.names.spelling(d.name) == "main") check_main(spec, sem, d, lang);
  DeclAttributes combined_attrs = spec.attributes;
  combined_attrs.merge(d.attributes);
  const auto visibility = combined_attrs.visibility;
  const bool ordinary_external = !template_ && !explicit_ && !ordinary_friend &&
                                 sem.linkage == ast::Linkage::external && (!d.qualified || d.scope.ns);
  const bool class_member_def = !template_ && !explicit_ && !ordinary_friend &&
                                sem.linkage == ast::Linkage::external && d.qualified && !d.scope.ns;
  if ((ordinary_external || class_member_def) && visibility == ast::GnuVisibility::hidden && (fn || !var_))
    sem.hidden_visibility = true;
  if (class_member_def && visibility == ast::GnuVisibility::default_)
    sem.explicit_default_visibility = true;
  if (ordinary_external && !(sem.flags & (sema::decl_flag::inline_ | sema::decl_flag::member))) {
    const bool wasm_target = p_->world().target.object_format == ast::ObjectFormat::wasm;
    const bool object_reference = !fn && !var_ && !definition && !reference &&
                                  (p_->world().target.triple == ast::x86_64_linux.triple || wasm_target);
    const bool wasm_weak_object = wasm_target && !fn && !var_ && !reference;
    if ((fn || object_reference || wasm_weak_object) && combined_attrs.weak) sem.explicit_weak = true;
    if (fn) {
      sem.explicit_default_visibility = visibility == ast::GnuVisibility::default_;
      // A qualified definition uses the namespace facts from its resolved declaration.
      if (!d.qualified) sem.namespace_visibility = p_->namespace_visibility_[k_];
    }
  }
  if (!template_ && !pattern && !fn && !combined_attrs.export_name.empty()) {
    s_.diag(d.name_at, Diag::attributes_not_allowed);
    return false;
  }
  if (combined_attrs.bad_init_priority || (fn && combined_attrs.init_priority)) {
    s_.diag(d.name_at, Diag::attributes_not_allowed);
    return false;
  }
  std::optional<u32> inherited_init_priority;
  if (!fn && !pattern && sem.entity != EntityId::none) {
    if (const auto* sa = p_->symbol_attrs(sem.entity); sa && sa->init_priority)
      inherited_init_priority = sa->init_priority;
    if (!inherited_init_priority && var_) {
      if (var_->primary) {
        const EntityId tmpl = s_.world().entities.rec(sem.entity).templ;
        if (tmpl != EntityId::none)
          if (const auto* sa = p_->symbol_attrs(tmpl); sa && sa->init_priority)
            inherited_init_priority = sa->init_priority;
        if (!inherited_init_priority && var_->primary->entity != EntityId::none)
          if (const auto* sa = p_->symbol_attrs(var_->primary->entity); sa && sa->init_priority)
            inherited_init_priority = sa->init_priority;
      } else if (!var_->member) {
        // Partial specialization instantiation: inherit only from its own earlier declarations,
        // not from the primary template.
        const auto decls = p_->item_sema(k_).value.decls;
        if (s_.ins().seqs.size(decls) > 0) {
          const EntityId partial_entity = s_.ins().seqs.at(decls, 0).entity;
          if (partial_entity != EntityId::none)
            if (const auto* sa = p_->symbol_attrs(partial_entity); sa && sa->init_priority)
              inherited_init_priority = sa->init_priority;
        }
      }
    }
  }
  const std::optional<u32> effective_init_priority =
      combined_attrs.init_priority ? combined_attrs.init_priority : inherited_init_priority;
  if (!fn && effective_init_priority) {
    const QualType init_elem = types.innermost_array_element(d.type);
    if (!types.is_dependent(init_elem) && !types.has_placeholder(init_elem) && !types.is_class(init_elem)) {
      s_.diag(d.name_at, Diag::attributes_not_allowed);
      return false;
    }
  }

  // The initializer ([dcl.init]); the name is in scope from the end of its declarator.
  // An explicit or partial specialization, or an instantiation, declares no name: the
  // template's name still names the template in its initializer.
  if (!var_ && !(sem.flags & (sema::decl_flag::specialization | sema::decl_flag::partial | sema::decl_flag::friend_)))
    s_.own.push_back({d.name, sem});
  p_->declared(sem, k_);
  if (static_member_definition && (sem.flags & sema::decl_flag::definition))
    p_->static_member_definitions_.try_emplace(std::to_underlying(sem.entity), k_);
  const AtItem::RestoreInitializerTemplate restore_initializer{q_};
  if (has_init && !d.qualified) {
    const ast::DeclSema* primary = nullptr;
    if (var_ && var_->primary) primary = &*var_->primary;
    else if (pattern && s_.world().entities.rec(sem.entity).kind == sema::EntityKind::variable_template) primary = &sem;
    if (primary)
      q_.initializer_template = AtItem::InitializerTemplate{
          d.name, {p_->id(k_), ast::make_decl_ord(ast::DeclClass::syntactic, ord)}, primary};
  }
  Ex init;
  sema::ConstId value = sema::ConstId::none;
  // A variable owns the closure types of its initializer's lambdas (docs/design/closures.md).
  std::optional<sema::Sema::ClosureOwner> owner;
  if (!fn) owner = variable_closures(sem.entity, spec.is_inline || template_ || var_);
  const sema::Sema::ClosureOwnerScope closures(s_, owner);
  // [dcl.constinit]: a reachable declaration's requirement applies to initialization.
  if (spec.is_constinit) {
    auto entry = p_->constinit_declarations_.try_emplace(sem.entity, k_).first;
    entry->second = std::min(entry->second, k_);
  }
  const auto constinit_decl = p_->constinit_declarations_.find(sem.entity);
  const bool requires_constinit = constinit_decl != p_->constinit_declarations_.end() && constinit_decl->second <= k_;
  const bool replay_defaults = !fn && definition && !spec.is_inline && !spec.is_constexpr && !requires_constinit &&
                               !template_ && !var_ && !explicit_ && !(d.qualified && d.scope.type) &&
                               s_.can_replay_default_members(d.type) && !p_->inline_declared(sem.entity, k_);
  const sema::Sema::DefaultMemberScope defaults(s_, replay_defaults);
  // An initializer that is not a constant expression initializes the variable dynamically
  // ([basic.start.dynamic]), by the unit's initialization function, unless it must be constant
  // ([dcl.constexpr], [dcl.constinit]) or is not supported yet: a scalar's the front end has no
  // code for. One with vague linkage (an inline variable, a template's specialization) runs under
  // a guard, once.
  auto dynamic_ok = [&](u32 at, std::uint64_t reason) {
    if (EntityId entity = s_.folded_immediate_result; entity != EntityId::none) {
      s_.diag(at, Diag::immediate_address, s_.world().entities.rec(entity).name);
      return false;
    }
    if (spec.is_constexpr || requires_constinit) {
      s_.diag(at, Diag::not_constant, reason);
      return false;
    }
    bool object = types.is_class(element_type(d.type)) || types.is_array(d.type);  // evaluated in parts, if at all
    if ((reference && !ordinary_reference) || (!object && !sema::has_runtime_code(reason))) {
      s_.diag(at, Diag::nonconstant_initializer, reason);
      return false;
    }
    return true;
  };
  auto evaluate_reference = [&](u32 at) {
    sema::Evaluated v = sema::Evaluator(s_, q_).evaluate_reference_initializer(init);
    if (v.value) {
      value = *v.value;
      p_->set_constant(sem.entity, value, k_);  // a reference is potentially constant ([expr.const.init])
    } else if (!v.dependent && !v.diagnosed_failure()) {
      dynamic_ok(at, v.reason);
    }
  };
  const auto constant_destruction = [&](ConstId initialized, u32 at) {
    return !spec.is_constexpr || sema::Evaluator(s_, q_).check_constant_destruction(d.type, initialized, at);
  };
  // A constexpr variable without an initializer is constant-initialized when its type is
  // const-default-constructible ([dcl.constexpr], [expr.const.init], [dcl.init.general]/8):
  // the value its default-initialization gives it.
  const auto constexpr_default_init = [&](const Ex& di) {
    if (!di.ok() || !s_.const_default_constructible(d.type)) return false;
    const sema::Evaluated v = sema::Evaluator(s_, q_).evaluate_initializer(di);
    if (!v.value) return false;
    init = di;
    if (constant_destruction(*v.value, d.name_at)) {
      value = *v.value;
      p_->set_constant(sem.entity, value, k_);
    }
    return true;
  };
  if (fn && has_init && !is_function_def) {
    s_.diag(ps_.pos(), Diag::function_initialized, d.name);
    ps_.skip_to_semi();
  } else if (!fn && (early || ps_.is(Tk::l_brace) || (ps_.is(Tk::equal) && ps_.kind(1) == Tk::l_brace))) {
    // List-initialization; constant initialization when every element is a constant
    // ([basic.start.static]).
    const auto form = early_form_ ? *std::exchange(early_form_, std::nullopt)
                      : ps_.accept(Tk::equal) ? sema::Construction::copy_list : sema::Construction::direct_list;
    auto b = early ? std::move(early) : ps_.braced_init_list();
    init = s_.list_init(d.type, *b, form, /*extend_reference=*/true);
    if (init.ok() && !pattern) {
      if (ordinary_reference) {
        evaluate_reference(b->begin);
      } else {
        const auto v = sema::Evaluator(s_, q_).evaluate_initializer(init);
        if (v.value) {
          if (constant_destruction(*v.value, b->begin)) {
            value = *v.value;
            if (spec.is_constexpr) p_->set_constant(sem.entity, value, k_);
          }
        } else if (!v.diagnosed_failure()) {
          dynamic_ok(b->begin, v.reason);
        }
      }
    }
  } else if (!fn && (early_expr || ps_.accept(Tk::equal))) {
    early_form_.reset();
    {
      Ex e = early_expr ? *early_expr : ps_.assignment_expression();
      init = s_.types().is_reference(d.type) ? s_.convert(e, d.type, e.begin)
                                             : s_.extended_aggregate(s_.convert(e, d.type, e.begin));
      if (init.ok() && !pattern && ordinary_reference) {
        evaluate_reference(e.begin);
      } else if (init.ok() && !pattern) {
        // [basic.start.static]: constant or dynamic initialization.
        // A constexpr or constinit variable must be constant-initialized ([dcl.constexpr],
        // [dcl.constinit]); a constexpr one, and a const integral one that is, are usable in
        // constant expressions ([expr.const]).
        // An enum literal already carries the underlying integer constant.
        // BOOTSTRAP: -Wmaybe-uninitialized: the literal's value, not the std::optional<Literal>,
        // is kept. At -O3 GCC 16.2 reports the optional's payload as possibly uninitialized at
        // `lit->value` (#748). Without the bug:
        //   auto lit = types.is_enum(d.type) ? s_.as<ast::Literal>(init) : std::nullopt;
        //   ... lit ? sema::Evaluated{lit->value, 0, true} : ...
        ConstId lit = ConstId::none;
        if (types.is_enum(d.type))
          if (auto l = s_.as<ast::Literal>(init)) lit = l->value;
        // Evaluate an aggregate or character array by its elements ([dcl.init.aggr], [dcl.init.string]).
        sema::Evaluator evaluator(s_, q_);
        sema::Evaluated v = lit != ConstId::none ? sema::Evaluated{lit, 0, true}
                                : s_.as<ast::InitList>(init) ? evaluator.evaluate_initializer(init) : evaluator.evaluate(init);
        if (v.value) {
          if (constant_destruction(*v.value, e.begin)) {
            value = *v.value;
            if (spec.is_constexpr || (sema::Types::is_const(d.type) && !sema::Types::is_volatile(d.type) &&
                                      types.is_integral(d.type)))
              p_->set_constant(sem.entity, value, k_);
          }
        } else if (!v.diagnosed_failure()) {
          dynamic_ok(e.begin, v.reason);
        }
      }
    }
  } else if (!fn && (early_args_ || ps_.is(Tk::l_paren))) {
    // Direct-initialization ([dcl.init.general]): `T x(args)`, constant or dynamic; a pattern's
    // is evaluated in its specializations.
    u32 open = ps_.pos();
    std::vector<Ex> args;
    bool closed = true;
    if (early_args_) {
      open = early_args_->first;
      args = std::move(early_args_->second);
      early_args_.reset();
    } else {
      ps_.bump();
      if (!ps_.is(Tk::r_paren))
        do {
          for (const Ex& x : ps_.expandable([&] { return ps_.assignment_expression(); }))
            args.push_back(x);
        } while (ps_.accept(Tk::comma));
      closed = ps_.expect(Tk::r_paren);
    }
    const bool args_ok = std::ranges::all_of(args, &Ex::ok);
    if (!closed) {
      ps_.skip_to_semi();
    } else if (!args_ok) {
      // An expansion or operand error was already diagnosed.
    } else if (s_.compatibility() == ast::Compatibility::gcc && args.size() > 1 &&
               !types.is_dependent(d.type) && !types.is_class(d.type) && !types.is_array(d.type)) {
      s_.diag(open, Diag::not_supported, Tk::l_paren);
    } else if (pattern) {
    } else if (types.is_dependent(d.type) || s_.any_dependent(args)) {
      init = s_.construct(d.type, std::move(args), open, ps_.pos());
    } else if (types.is_class(d.type)) {
      const bool allow_base_copy = !spec.is_constexpr && !s_.immediate_context;
      const bool aggregate_fallback = s_.can_parenthesize_aggregate(d.type, args, allow_base_copy);
      if (args.empty() && !s_.has_user_ctors(d.type) && !s_.has_implicit_constructor(d.type)) {
        if (s_.require_complete(d.type, open)) {
          if (s_.default_deleted(d.type)) s_.diag(d.name_at, Diag::deleted_constructor, d.type);
          else init = s_.value_init(d.type, open, ps_.pos());
        }
      } else {
        const auto form = aggregate_fallback ? sema::Construction::direct_paren_aggregate
                                             : sema::Construction::direct;
        init = s_.extended_aggregate(s_.construct(d.type, std::move(args), open, ps_.pos(), form));
      }
    } else if (types.is_array(d.type)) {
      s_.diag(open, Diag::not_supported, Tk::l_paren);
    } else if (args.empty()) {
      if (ordinary_reference) s_.diag(d.name_at, Diag::reference_uninitialized);
      else if (reference) s_.diag(open, Diag::not_supported, Tk::l_paren);
      else init = s_.value_init(d.type, open, ps_.pos());
    } else if (args.size() == 1 && ordinary_reference) {
      init = s_.bind_reference(args[0], d.type, open, false, sema::ReferenceInit::direct);
    } else if (args.size() == 1 && !reference) {
      init = s_.convert(args[0], d.type, open);
    } else {
      s_.diag(open, Diag::not_supported, Tk::l_paren);  // a list for a scalar or an array
    }
    if (init.ok() && ordinary_reference) {
      evaluate_reference(open);
    } else if (init.ok() && !types.is_class(d.type)) {
      sema::Evaluated v = sema::Evaluator(s_, q_).evaluate(init);
      if (v.value) {
        value = *v.value;
        if (spec.is_constexpr || (sema::Types::is_const(d.type) && !sema::Types::is_volatile(d.type) && types.is_integral(d.type)))
          p_->set_constant(sem.entity, *v.value, k_);
      } else if (!v.diagnosed_failure()) {
        dynamic_ok(open, v.reason);
      }
    } else if (init.ok()) {
      // A class object: constant initialization when the constructor call is a constant
      // expression, for a class the evaluator can represent ([basic.start.static]).
      sema::Evaluated v = sema::Evaluator(s_, q_).evaluate_initializer(init);
      if (v.value) {
        if (constant_destruction(*v.value, open)) {
          value = *v.value;
          if (spec.is_constexpr) p_->set_constant(sem.entity, value, k_);
        }
      } else if (!v.diagnosed_failure()) {
        dynamic_ok(open, v.reason);
      }
    }
  } else if (pattern) {
    // Its specializations' types are complete, or not ([temp.inst]/7).
  } else if (ordinary_reference && definition) {
    s_.diag(d.name_at, Diag::reference_uninitialized);  // [dcl.ref]/5
  } else if (!fn && definition && !s_.require_complete(d.type, d.name_at)) {
    // A definition needs a complete object type ([basic.def]).
  } else if (!fn && definition && !types.is_dependent(d.type) && s_.has_user_ctors(element_type(d.type))) {
    // Default-initialization by a constructor of an object or each element. A selected trivial
    // defaulted tag constructor has no dynamic work ([basic.start.static]).
    init = s_.default_init(d.type, d.name_at, ps_.pos());
    if (init.ok()) {
      const bool trivial = s_.as<ast::DefaultInit>(init).has_value();
      const QualType object = types.canonical(d.type);
      const auto tag = trivial && s_.is_defaulted_tag_initializer(init) ? constant_initializer(init) : std::nullopt;
      if (trivial && !tag) {
        // A trivial default constructor does nothing: static storage is zero ([basic.start.static]).
        if (spec.is_constexpr && !constexpr_default_init(init)) s_.diag(d.name_at, Diag::constexpr_uninitialized, d.name);
        else if (!spec.is_constexpr && sema::Types::is_const(object) && !s_.const_default_constructible(object))
          s_.diag(d.name_at, Diag::const_uninitialized, d.name);
      } else if (tag) {
        value = *tag;
        if (spec.is_constexpr) p_->set_constant(sem.entity, value, k_);
      } else if (const auto constant = var_ ? constant_initializer(init) : std::nullopt) {
        // A specialization has no dynamic initialization yet (#368); a constexpr constructor
        // initializes it constantly ([basic.start.static]/2).
        value = *constant;
      } else {
        dynamic_ok(d.name_at, sema::reason_unsupported);
      }
    }
  } else if (!fn && definition && s_.has_member_inits(d.type)) {
    // Zero-initialization, then the default member initializers ([basic.start.static]), or, if
    // they are not constant, dynamic initialization ([basic.start.dynamic]).
    Ex di = s_.default_init(d.type, d.name_at, ps_.pos());
    if (auto v = di.ok() ? constant_initializer(di) : std::nullopt) {
      if (constant_destruction(*v, d.name_at)) {
        value = *v;
        if (spec.is_constexpr) p_->set_constant(sem.entity, value, k_);
      }
    } else if (di.ok() && dynamic_ok(d.name_at, sema::reason_unsupported)) {
      init = di;
    }
  } else if (!fn && d.qualified) {
    // [class.static.data]/4: the definition of a member initialized in its class repeats no
    // initializer, and has the class's value.
    if (auto v = p_->constant_value(sem.entity, k_)) value = *v;
    else if (sema::Types::is_const(d.type)) s_.diag(d.name_at, Diag::const_uninitialized, d.name);
  } else if (!fn && spec.is_constexpr) {
    const bool constant = definition && !types.is_dependent(d.type) && types.is_class(element_type(d.type)) &&
                          s_.require_complete(d.type, d.name_at) &&
                          constexpr_default_init(s_.default_init(d.type, d.name_at, ps_.pos()));
    if (!constant) s_.diag(d.name_at, Diag::constexpr_uninitialized, d.name);
  } else if (!fn && sema::Types::is_const(d.type) && !effective_extern) {
    s_.diag(d.name_at, Diag::const_uninitialized, d.name);
  }
  if (!fn && definition && !pattern) s_.check_destructor_access(d.type, d.name_at);
  if (value != ConstId::none &&
      (requires_constinit || s_.folded_immediate_result != EntityId::none ||
       (spec.is_constexpr && s_.compatibility() != ast::Compatibility::spec)))
    s_.check_immediate_initializer(value, init.begin);
  s_.permit_constant_initializer(d.begin, d.type, value);
  declarators_.push_back(s_.node(ast::Declarator{ord, sema::Sema::at(init, d.begin), value}, d.begin, ps_.pos()));
  decls_.push_back(sem);
  if (!d.asm_label.empty()) {
    // GCC uses the last label. The other modes diagnose a conflicting redeclaration.
    std::string earlier = p_->asm_label(sem.entity);
    if (p_->compatibility() != ast::Compatibility::gcc && !earlier.empty() && earlier != d.asm_label) {
      s_.diag(d.name_at, Diag::asm_label_conflict, d.name);
      return false;
    }
    auto& label = p_->asm_labels_[std::to_underlying(sem.entity)];
    if (label.spelling.empty() || std::pair{k_, d.name_at} > std::pair{label.item, label.offset})
      label = {k_, d.name_at, d.asm_label};
  }
  if (sem.entity != EntityId::none) {
    const bool allow_general = !template_ && !pattern;
    const bool has_wasm_fn_attrs =
        fn && (!combined_attrs.export_name.empty() || !combined_attrs.import_module.empty() ||
               !combined_attrs.import_name.empty());
    if ((allow_general && (combined_attrs.used || combined_attrs.alignas_bytes != 0 ||
                           (fn && combined_attrs.constructor_priority))) ||
        has_wasm_fn_attrs) {
      auto& sa = p_->symbol_attrs_[std::to_underlying(sem.entity)];
      if (allow_general) {
        sa.used |= combined_attrs.used;
        if (combined_attrs.alignas_bytes > sa.var_align) sa.var_align = combined_attrs.alignas_bytes;
        if (fn && combined_attrs.constructor_priority &&
            (!sa.constructor_priority || *combined_attrs.constructor_priority != 65535u))
          sa.constructor_priority = combined_attrs.constructor_priority;
      }
      if (has_wasm_fn_attrs) {
        if (!combined_attrs.export_name.empty()) sa.export_name = combined_attrs.export_name;
        if (!combined_attrs.import_module.empty()) sa.import_module = combined_attrs.import_module;
        if (!combined_attrs.import_name.empty()) sa.import_name = combined_attrs.import_name;
      }
    }
  }
  if (sem.entity != EntityId::none && !fn && effective_init_priority) {
    p_->symbol_attrs_[std::to_underlying(sem.entity)].init_priority = effective_init_priority;
  }
  return true;
}

auto ItemAnalysis::deduce_variable(parse::Declarator& d, std::unique_ptr<sema::Braced>& list, std::optional<Ex>& expr, bool pattern) -> bool {
  sema::Types& types = s_.types();
  early_form_.reset();
  early_args_.reset();
  // A placeholder for a deduced class type ([dcl.type.class.deduct]): class template argument
  // deduction from the initializer, which is kept for the initialization below.
  if (const EntityId templ = types.deduced_class_in(d.type); templ != EntityId::none) {
    if (types.kind(d.type) != sema::TypeKind::placeholder) {
      s_.diag(d.name_at, Diag::class_deduction_declarator, d.type, d.name);
      return false;
    }
    if (!ps_.is(Tk::equal) && !ps_.is(Tk::l_brace) && !ps_.is(Tk::l_paren)) {
      s_.diag(d.name_at, Diag::class_deduction_uninitialized, d.name);
      return false;
    }
    auto in = ps_.deduced_initializer();
    if (!in.ok) return false;
    auto t = s_.deduce_class_type(templ, in.args, in.list.get(), in.form, in.open, ps_.pos());
    if (!t) return false;
    if (pattern && types.is_dependent(*t)) return true;
    // Every declarator deduces the same type ([dcl.type.class.deduct]/1, [dcl.type.auto.deduct]/2).
    if (auto_replaced_ && !types.is_dependent(*t) && !types.is_dependent(*auto_replaced_) &&
        types.canonical(*auto_replaced_) != types.canonical(*t)) {
      s_.diag(d.name_at, Diag::class_deduction_inconsistent, d.name, *t, *auto_replaced_);
      return false;
    }
    auto_replaced_ = *t;
    d.type = types.add_cv(*t, sema::Types::cv(d.type));
    early_form_ = in.form;
    if (in.list) list = std::move(in.list);
    else if (in.form == sema::Construction::copy) expr = in.args[0];
    else early_args_ = std::pair{in.open, std::move(in.args)};
    return true;
  }
  Ex e;
  if (ps_.is(Tk::equal) && ps_.kind(1) != Tk::l_brace) {
    ps_.bump();
    e = ps_.assignment_expression();
    expr = e;
  } else if (ps_.is(Tk::l_brace)) {
    list = ps_.braced_init_list();
    if (list->clauses.size() != 1 || list->clauses[0].list || list->clauses[0].designated) {
      s_.diag(list->begin, Diag::auto_list, sema::u64(list->clauses.size()));
      return false;
    }
    e = list->clauses[0].expr;
  } else if (ps_.is(Tk::equal) || ps_.is(Tk::l_paren)) {
    // `= {…}` deduces std::initializer_list; `(e)` is not supported at namespace scope yet.
    s_.diag(ps_.pos() + (ps_.is(Tk::equal) ? 1 : 0), Diag::not_supported, ps_.is(Tk::equal) ? Tk::l_brace : Tk::l_paren);
    return false;
  } else {
    s_.diag(d.name_at, Diag::auto_uninitialized, d.name);
    return false;
  }
  if (!e.ok()) return false;
  QualType r{};
  auto t = s_.deduce_placeholder(d.type, e, e.begin, &r);
  if (!t) return false;
  if (auto_replaced_ && !types.is_dependent(r) && !types.is_dependent(*auto_replaced_) &&
      types.canonical(*auto_replaced_) != types.canonical(r)) {
    s_.diag(d.name_at, Diag::auto_inconsistent, d.type, r, *auto_replaced_);
    return false;
  }
  auto_replaced_ = r;
  if (types.is_void(*t)) {
    s_.diag(d.name_at, Diag::void_variable, d.name);
    return false;
  }
  if (!(pattern && types.is_dependent(*t))) d.type = *t;
  return true;
}

auto ItemAnalysis::explicit_declaration(const DeclSpec& spec, const parse::Declarator& d, ast::DeclSema& sem, u16 flags, bool fn, bool definition, bool has_init) -> bool {
  sem.flags = u16(flags | sema::decl_flag::specialization);
  std::vector<ast::TemplateArg> given = d.template_args.value_or(std::vector<ast::TemplateArg>{});
  if (!defaults_allowed(d.params, false, d.name)) return false;  // [dcl.fct.default]/4: no explicit specialization's
  std::vector<ast::ParamSema> params;
  for (const parse::Param& p : d.params) params.push_back({EntityId::none, p.type, p.name, p.default_arg, p.element ? sema::param_flag::pack_element : u16(0)});
  sem.params = b_.seq(std::span<const ast::ParamSema>(params));
  // `template<> R X<args>::f(…)`: a member of a class template specialization, defined here
  // instead of instantiated ([temp.expl.spec]/1). Members of the template itself are not
  // supported yet.
  // `template <> constexpr bool ns::v<X> = true;`: a variable template of the namespace the
  // nested-name-specifier nominates, specialized from a scope enclosing it ([temp.expl.spec]/2,
  // [dcl.meaning.general]/2.3).
  if (d.qualified && !fn && d.scope.ns) {
    auto tmpl = s_.namespace_template(*d.scope.ns, d.name, ast::DeclKind::variable, d.name_at);
    if (!tmpl || !d.template_args) {
      s_.diag(d.name_at, Diag::not_a_template, d.name);
      return false;
    }
    if (!Program::encloses(p_->ns_of(k_), p_->namespace_path(*d.scope.ns))) {
      s_.diag(d.qualifier_at, Diag::specialization_namespace, d.name);
      return false;
    }
    auto full = s_.template_arguments(*tmpl, given, d.template_args_at);
    if (!full) return false;
    sem.entity = s_.variable_specialization(tmpl->entity, *full);
  } else if (d.qualified) {
    const bool of_specialization = d.scope.type && s_.types().is_class(*d.scope.type) && !d.template_args &&
                                   s_.world().entities.rec(s_.types().class_of(*d.scope.type)).templ != EntityId::none;
    if (!of_specialization) {
      s_.diag(d.qualifier_at, Diag::not_supported, Tk::kw_template);
      return false;
    }
    // An explicitly specialized class's members are its own, defined without `template<>`
    // ([temp.expl.spec]).
    if (p_->explicitly_specialized(s_.types().class_of(*d.scope.type), k_)) {
      s_.diag(d.qualifier_at, Diag::member_of_explicit_specialization,
              s_.world().entities.rec(s_.types().class_of(*d.scope.type)).name);
      return false;
    }
    if (!define_member(spec, d, sem, fn, definition, has_init)) return false;
    s_.current_class = s_.world().entities.rec(sem.entity).scope;
    return true;
  } else if (fn) {
    sema::Templates t = s_.templates();
    std::vector<std::pair<ast::DeclSema, std::vector<ast::TemplateArg>>> found;
    for (DeclId p : q_.visible_decls(d.name))
      if (auto ds = p_->decl_sema(p); ds && ds->kind == ast::DeclKind::function && (ds->flags & sema::decl_flag::template_) &&
                                      std::ranges::none_of(found, [&](const auto& f) { return f.first.entity == ds->entity; }))
        if (auto a = t.deduce_declaration(*ds, sem.type, given, /*address=*/false, /*compare_exception=*/false))
          found.push_back({*ds, std::move(*a)});
    if (found.empty()) {
      s_.diag(d.name_at, Diag::no_template_matches, d.name);
      return false;
    }
    std::size_t n = s_.types().rec(sem.type).params.size();
    auto best = std::ranges::find_if(found, [&](const auto& f) {
      return std::ranges::all_of(found, [&](const auto& g) { return &f == &g || t.more_specialized(f.first, g.first, n); });
    });
    if (best == found.end()) {
      s_.diag(d.name_at, Diag::ambiguous_specialization, d.name);
      return false;
    }
    // The chosen specialization needs the primary's deferred exception specification here.
    const auto primary = t.specialization_type(best->first, best->second);
    if (!primary) return false;
    const auto specialization = s_.specialization(best->first, best->second, *primary);
    const auto resolved = q_.replay_exception_specification(s_, best->first, specialization, *primary,
                                                             /*compare_primary=*/true);
    if (!resolved) return false;
    if (s_.types().rec(*resolved).fn_noexcept != s_.types().rec(sem.type).fn_noexcept) {
      s_.diag(d.name_at, Diag::specialization_exception_specification, d.name);
      return false;
    }
    sem.entity = s_.specialization(best->first, best->second, sem.type);
  } else {
    auto tmpl = s_.variable_template(d.name);
    if (!tmpl || !d.template_args) {
      s_.diag(d.name_at, Diag::not_a_template, d.name);
      return false;
    }
    auto full = s_.template_arguments(*tmpl, given, d.template_args_at);
    if (!full) return false;
    sem.entity = s_.variable_specialization(tmpl->entity, *full);
  }
  // An earlier explicit specialization's definition; an instantiation's is diagnosed at the end.
  if (auto prior = p_->declaration(sem.entity, k_);
      prior && definition && (prior->flags & sema::decl_flag::definition) && (prior->flags & sema::decl_flag::specialization)) {
    s_.diag(d.name_at, Diag::redefinition, d.name);
    return false;
  }
  p_->specialization_named_at(sem.entity, d.name_at);
  return true;
}

std::optional<engine::DiagnosticNote> AtomAnalysis::integer_comparison_failure(engine::DiagnosticRange written) {
  if (!evaluated_false_ || !comparison_) return std::nullopt;
  const auto [predicate, type, left, right] = *comparison_;
  const auto spelling = [predicate] {
    using enum ir::Pred;
    switch (predicate) {
    case eq: return Tk::equalequal;
    case ne: return Tk::exclaimequal;
    case slt: case ult: case lt: return Tk::less;
    case sle: case ule: case le: return Tk::lessequal;
    case sgt: case ugt: case gt: return Tk::greater;
    case sge: case uge: case ge: return Tk::greaterequal;
    }
    return Tk::eof;
  }();
  if (spelling == Tk::eof || !s_.types().builtin_of(type)) return std::nullopt;
  auto& values = p_->world().values;
  return engine::DiagnosticNote{written, sema::diag_id(Diag::constraint_false_integer_comparison),
      {s_.arg(values.integer(type, left)), s_.arg(spelling), s_.arg(values.integer(type, right))}};
}

auto AtomAnalysis::run(std::vector<engine::Diagnostic>& hard, bool* substitution_failed) -> std::optional<bool> {
  auto& ins = p_->world().ins;
  // A satisfaction check is a constant evaluation that no code runs ([temp.constr.atomic]/3).
  // The specializations it instantiates are checked, not emitted, unless a native use requires
  // them as well (#2443).
  struct CheckedOnly {
    Program* p;
    std::size_t functions = p->instance_order_.size();
    std::size_t variables = p->var_instances_.size();
    std::size_t members = p->member_initializers_.size();
    ~CheckedOnly() { p->mark_type_only_instances(functions, variables, members); }
  } checked_only{p_};
  s_.current_class = atom_.lookup_class;
  // Whether a constrained special member is eligible is decided before its class specialization
  // is published ([special]/6): a name in the atom is that specialization's member declared so
  // far, not its template's (#2156).
  if (atom_.lookup_class != EntityId::none && !p_->classes_.find(atom_.lookup_class) &&
      p_->class_patterns_.contains(std::to_underlying(atom_.lookup_class)))
    q_.instantiating = atom_.lookup_class;
  // A lambda in it belongs to no declaration: its closure type is this satisfaction's own.
  s_.satisfying_atom = true;
  s_.declaration_part = true;
  sema::Fp128 closures = ast::mix(ast::seed("ycxx.parse.atom-closure"), ins.items.fp(atom_.item));
  closures = ast::mix(ast::mix(closures, u64(atom_.begin)), u64(atom_.end));
  for (ConstId e : ins.seqs.elements(atom_.mapping))
    closures = e == ConstId::none ? ast::mix(closures, u64(0)) : ast::mix(closures, ins.values.fp(e));
  // The pack expansions its definition recorded, at the atom's own offsets.
  if (const auto* recorded = p_->expansions(k_, 0)) {
    for (sema::Expansion x : *recorded)
      if (x.begin >= atom_.begin && x.end <= atom_.end) expansions_.push_back({x.begin - atom_.begin, x.end - atom_.begin, x.packs});
    s_.expansions_override = &expansions_;
  }
  const EntityId around = atom_.lookup_class != EntityId::none ? atom_.lookup_class : p_->namespace_entity(p_->ns_of(k_));
  const sema::Sema::ClosureOwnerScope owner(s_, sema::Sema::ClosureOwner{around, ast::Linkage::internal, closures});
  for (auto& head : p_->enclosing_heads(k_)) s_.template_scopes.push_back(std::move(head));
  const ast::ItemSema& is = p_->item_sema(k_).value;
  // A deduction-guide declares no entity: its template head is kept with the guide
  // ([temp.deduct.guide]), and its requires-clause names that head's parameters.
  std::optional<ast::DeclSema> declared;
  if (ins.seqs.size(is.decls) > 0) declared = ins.seqs.at(is.decls, 0);
  else if (auto g = p_->deduction_guides_.find(k_); g != p_->deduction_guides_.end()) declared = g->second.guide.decl;
  if (declared) {
    const ast::DeclSema& d = *declared;
    if (ins.seqs.size(d.template_params) > 0) {
      s_.template_scopes.push_back(ins.seqs.elements(d.template_params));
      const bool member_template = atom_.lookup_class != EntityId::none && d.kind == ast::DeclKind::function;
      // Normalization places a named concept's atom in the concept's declaration, with
      // the actual arguments supplied by the candidate being checked.
      if ((member_template || d.kind == ast::DeclKind::concept_) && !explicit_specifier_)
        s_.constraint_binding_notes = &binding_notes_;
    }
    if (atom_.lookup_class != EntityId::none && p_->this_type(d)) {
      const auto cv = s_.types().rec(d.type).fn_cv;
      s_.this_type = s_.types().pointer(s_.types().add_cv(s_.types().class_type(atom_.lookup_class), cv));
    }
  }
  const bool in_lambda = ins.seqs.size(atom_.lambda_scope) != 0;
  const auto lambda = in_lambda ? ins.seqs.at(atom_.lambda_scope, 0) : ast::AtomLambdaScope{};
  if (ins.seqs.size(lambda.head) != 0)
    s_.template_scopes.push_back(ins.seqs.elements(lambda.head));
  sema::Templates t = s_.templates();
  // Spelled in a member of a class template specialization (a member template's constraint or
  // explicit-specifier): the enclosing class templates' parameters have the specialization's
  // arguments, as when the member was instantiated ([temp.inst]).
  for (EntityId c = atom_.lookup_class; c != EntityId::none; c = p_->world().entities.rec(c).scope) {
    const auto kind = p_->world().entities.rec(c).kind;
    if (kind != sema::EntityKind::class_ && kind != sema::EntityKind::class_template) break;
    if (auto args = p_->class_args_.find(std::to_underlying(c)); args != p_->class_args_.end()) {
      s_.template_args = args->second;
      break;
    }
  }
  if (s_.template_args.levels.size() > atom_.depth) s_.template_args.levels[atom_.depth].clear();
  s_.template_args.levels.resize(atom_.depth + 1);
  for (ConstId e : ins.seqs.elements(atom_.mapping))
    s_.template_args.levels[atom_.depth].push_back(e == ConstId::none ? std::nullopt : std::optional(t.mapping_arg(e)));
  // A normalized fold operand binds the element itself. Its spelling denotes
  // that single parameter throughout the atom's replay.
  for (auto& head : s_.template_scopes)
    for (auto& parameter : head)
      if (parameter.depth == atom_.depth && parameter.pack)
        if (auto arg = s_.template_args.at(parameter.depth, parameter.index); arg && arg->kind != ast::TemplateArgKind::pack)
          parameter.pack = false;
  // The function's parameters, of their substituted types, for an atom that names them.
  if (atom_.fn_params && (in_lambda || ins.seqs.size(is.decls) != 0)) {
    s_.push_scope();
    const auto params = in_lambda ? lambda.parameters : ins.seqs.at(is.decls, 0).params;
    for (const ast::ParamSema& prm : ins.seqs.elements(params)) {
      if (s_.types().kind(prm.type) == sema::TypeKind::pack_expansion) {
        const std::array pattern{t.type_arg(prm.type)};
        auto expanded = t.substitute_args(pattern, s_.template_args);
        if (expanded && std::ranges::none_of(*expanded, [&](const ast::TemplateArg& arg) { return s_.dependent(arg); })) {
          s_.declare_param_pack(prm.name);
          for (const ast::TemplateArg& element : *expanded)
            s_.declare_pack_element(prm.name, element.type);
          continue;
        }
      }
      auto ty = t.substitute(prm.type, s_.template_args);
      s_.declare_local(prm.name, ty ? *ty : prm.type, sema::local_flag::parameter, 0, false);
    }
  }
  // A value argument without a type of its own has its parameter's, substituted
  // ([temp.arg.nontype]). Verify enum conversions after a dependent mapping becomes concrete.
  for (const auto& head : s_.template_scopes) {
    if (head.empty() || head[0].depth != atom_.depth) continue;
    auto& mapped = s_.template_args.levels[atom_.depth];
    for (std::size_t i = 0; i < head.size() && i < mapped.size(); ++i) {
      auto& arg = mapped[i];
      if (!arg || arg->kind != ast::TemplateArgKind::value) continue;
      auto type = t.substitute(head[i].type, s_.template_args);
      if (!type || s_.types().is_dependent(*type)) continue;
      if (s_.types().is_enum(*type) || (ins.values.is<ast::VInt>(arg->value) && s_.types().is_enum(arg->type))) {
        if (!ins.values.is<ast::VInt>(arg->value)) return false;
        auto converted = t.converted_value(*arg, *type);
        if (!converted) return false;
        arg = *converted;
      } else if (arg->type == QualType{}) {
        arg->type = *type;
      }
    }
  }
  Ex e = fold_ ? ps_.constraint_fold_satisfaction(*fold_) : ps_.expression();
  bool failed = !e.ok() || !ps_.at_end();
  if (!failed && ps_.replayed_expression_fold && s_.compatibility() == ast::Compatibility::gcc) {
    // GCC 16.2 checks the functions used by every substituted operand of a
    // written fold, even when evaluation later short-circuits that operand.
    const auto first_function = p_->instance_order_.size();
    const auto first_variable = p_->var_instances_.size();
    const auto first_member = p_->member_initializers_.size();
    for (const auto& demand : s_.demands) {
      if (demand.variable_type) continue;
      const auto* instance = p_->instance(demand.spec, q_.at_point.value_or(k_));
      if (!instance) continue;
      // A cached pattern probe has no native root, but this fold demands its callees be checked.
      if (p_->pattern_probe_instances_.contains(demand.spec)) p_->type_only_instances_.insert(demand.spec);
      if (instance->failed) {
        hard.append_range(instance->body.diags);
        failed = true;
      }
    }
    p_->mark_type_only_instances(first_function, first_variable, first_member);
  }
  for (const engine::Diagnostic& d : sink_) {
    if (sema::survives_substitution(d.id)) hard.push_back(d);
    failed = true;
  }
  if (q_.observed_type_trait_failure) return std::nullopt;
  if (failed && substitution_failed) *substitution_failed = true;
  if (failed) return false;
  if (explicit_specifier_) return explicit_value(e, hard, substitution_failed);
  QualType ty = sema::Types::unqualified(s_.types().canonical(s_.rvalue(e).type()));
  if (!s_.types().is(ty, sema::Builtin::bool_)) {
    s_.diag(0, Diag::constraint_not_bool, ty);
    hard.insert(hard.end(), sink_.begin(), sink_.end());
    return false;
  }
  Ex top = e;
  while (auto parens = s_.as<ast::Paren>(top)) top = s_.conversion_operand(top, parens->operand);
  bool integer_comparison = false;
  if (const auto binary = s_.as<ast::Binary>(top);
      !fold_ && binary && !(binary->info.flags & ast::Binary::rewritten_three_way)) {
    const auto left = s_.conversion_operand(top, binary->lhs);
    const auto right = s_.conversion_operand(top, binary->rhs);
    integer_comparison = left.end <= right.begin &&
        s_.types().is_integral(left.type()) && s_.types().is_integral(right.type());
  }
  sema::Evaluator evaluator(s_, q_);
  const auto value = s_.rvalue(e);
  sema::Evaluated v = integer_comparison
      ? evaluator.evaluate_constraint(value, comparison_) : evaluator.evaluate(value);
  if (v.type_trait_failure) return std::nullopt;
  if (!v.value) {
    s_.diag(0, Diag::constraint_not_constant, v.reason);
    hard.push_back(sink_.back());
    return false;
  }
  evaluated_false_ = p_->world().values.as_signed(*v.value) == 0;
  return !evaluated_false_;
}

auto BodyAnalysis::analyse() -> Result<ast::BodySema> {
  if (generic_ && generic_->g.part) {
    // In a declaration part, which may still be being analysed: what surrounds the lambda is in
    // its record.
    const EntityId cls = generic_->g.part->lookup_class;
    const bool specialization = cls != EntityId::none && p_->world().entities.rec(cls).templ != EntityId::none;
    if (specialization && !p_->class_items_.contains(std::to_underlying(cls))) at_->instantiating = cls;
    // At the point of the use, unless the class the lambda is in is still being defined there.
    if (at_->instantiating != EntityId::none || !p_->defining_outer_class(k_)) at_->at_point = generic_->point;
    s_.current_class = cls;
    s_.declaration_part = true;
    return generic_body();
  }
  const ast::ItemSema& is = p_->item_sema(k_).value;
  std::optional<ast::DeclSema> f;
  if (p_->world().ins.seqs.size(is.decls) > 0) f = p_->completed_declaration(p_->world().ins.seqs.at(is.decls, 0));
  std::optional<ast::DeclSema> pattern = f;
  const bool function_template = pattern && p_->world().ins.seqs.size(pattern->template_params) > 0;
  const bool keeps = !inst_ && (function_template || !p_->enclosing_heads(k_).empty());
  if (inst_) f = inst_->decl;
  Ex root;
  if (f && f->entity != EntityId::none && f->kind == ast::DeclKind::function &&
      !(f->flags & sema::decl_flag::deleted) && !p_->defaulted_member_definition(k_, *f) &&
      s_.require_supported_virtual_signature(s_.types().rec(f->type), 0)) {
    const auto signature = s_.types().rec(f->type);
    s_.set_return_type(signature.inner);
    // A consteval function's body is an immediate function context ([expr.const]).
    if (f->flags & sema::decl_flag::consteval_) s_.immediate_context = 1;
    s_.can_escalate_immediate = inst_ && function_template && !generic_ &&
                                (f->flags & sema::decl_flag::constexpr_) &&
                                !(f->flags & sema::decl_flag::destructor);
    // A member of a local class sees the block around the class ([class.local]), and the
    // arguments of a templated function's specialization.
    if (auto block = p_->local_block(k_, inst_ ? p_->world().entities.rec(f->entity).scope : EntityId::none)) {
      s_.template_args = block->template_args;
      s_.outer_block = std::move(block);
    }
    // A template's body is in the scope of its template-head ([basic.scope.temp]); an
    // instantiation's, with the arguments bound.
    for (auto& head : p_->enclosing_heads(k_)) s_.template_scopes.push_back(std::move(head));
    if (function_template)
      s_.template_scopes.push_back(p_->world().ins.seqs.elements(pattern->template_params));
    if (inst_) s_.template_args = inst_->args;
    // A member function's body sees its class's members ([basic.scope.class]) and `this`; a
    // body is looked up in the namespace of what it defines ([basic.lookup.unqual]/9).
    EntityId scope = p_->world().entities.rec(f->entity).scope;
    s_.current_function = f->entity;
    s_.in_function_body = true;
    s_.checking_virtual_body = f->is_virtual;
    s_.variadic_function_body = signature.variadic;
    // Its closures' members are defined wherever it is: an inline function, a member defined in
    // its class, or a specialization ([dcl.inline], [temp.inst]).
    s_.function_inline = (f->flags & sema::decl_flag::inline_) || inst_ ||
                         (it_->parent != items::none && p_->items().items[it_->parent].kind == ItemKind::class_def);
    if (f->flags & sema::decl_flag::member) {
      s_.current_class = scope;
      s_.this_type = p_->this_type(*f);
      if (inst_ && p_->classes_instantiating_.contains(std::to_underlying(s_.current_class)))
        static_cast<AtInstantiation&>(*q_).instantiating_class = s_.current_class;
      scope = p_->world().entities.rec(scope).scope;
    } else if (f->flags & sema::decl_flag::friend_) {
      // [class.mem.general]: the body is a complete-class context even though the
      // function belongs to the namespace and has no implicit object parameter. A class
      // template's friend is instantiated in the specialization that defines it.
      const EntityId templ = p_->world().entities.rec(f->entity).templ;
      const auto friend_of = p_->member_patterns_.find(std::to_underlying(templ != EntityId::none ? templ : f->entity));
      s_.current_class = inst_ && friend_of != p_->member_patterns_.end() ? friend_of->second.spec
                                                                           : p_->class_entity(it_->parent);
      p_->is_complete(s_.current_class, k_, true);
      at_->completing_class = s_.current_class;
    }
    if ((f->flags & sema::decl_flag::lang_c) && !(f->flags & sema::decl_flag::member)) {
      if (auto target = p_->qualified_c_functions_.find({k_, 0}); target != p_->qualified_c_functions_.end())
        at_->from = target->second;
    } else if (p_->is_namespace(scope)) {
      at_->from = p_->namespace_path(scope);
    }
    if (generic_) return generic_body();
    at_->checking_template_body = keeps;
    p_->running_bodies_.push_back({f->entity, k_, inst_});
    struct Pop {
      Program* p;
      ~Pop() { p->running_bodies_.pop_back(); }
    } pop{p_};
    // The parameters are the first locals, in their own scope ([basic.scope.param]).
    s_.push_scope();
    s_.guard_scope();
    // In an instantiation, a function parameter pack of the definition is its elements' names
    // ([temp.variadic]/8), however many there are.
    if (inst_)
      for (const ast::ParamSema& prm : p_->world().ins.seqs.elements(pattern->params))
        if (s_.types().kind(prm.type) == sema::TypeKind::pack_expansion) s_.declare_param_pack(prm.name);
    std::vector<u32> param_locals;
    for (const ast::ParamSema& prm : p_->world().ins.seqs.elements(f->params)) {
      if (prm.flags & sema::param_flag::pack_element) s_.declare_pack_element(prm.name, prm.type);
      else param_locals.push_back(s_.declare_local(prm.name, prm.type, sema::local_flag::parameter, 0, false));
    }
    // [dcl.fct.def.general]/2: a definition's class parameter and return types are complete in
    // its body, which instantiates a specialization among them ([temp.inst]/2), so that the
    // calling convention can classify them whether or not anything else does (#2165).
    if (!keeps) {
      const auto require_complete_class = [&](QualType t) {
        t = s_.types().canonical(t);
        if (s_.types().is_class(t) && !s_.types().is_dependent(t)) s_.require_complete(t, ps_.pos());
      };
      require_complete_class(signature.inner);
      for (const QualType t : signature.params) require_complete_class(t);
    }
    // Its first `co_await` or `co_return` makes it a coroutine ([dcl.fct.def.coroutine]/1).
    s_.coroutine_function = sema::Sema::CoroutineFunction{
        .flags = f->flags,
        .main = !(f->flags & (sema::decl_flag::member | sema::decl_flag::friend_)) &&
                (scope == EntityId::none || (p_->world().entities.rec(scope).scope == EntityId::none &&
                                             s_.ins().names.spelling(p_->world().entities.rec(scope).name).empty())) &&
                s_.ins().names.spelling(p_->world().entities.rec(f->entity).name) == "main",
        .variadic = signature.variadic,
        .packs = std::ranges::any_of(p_->world().ins.seqs.elements(f->params), [](const ast::ParamSema& prm) {
          return (prm.flags & sema::param_flag::pack_element) != 0;
        }),
        .params = param_locals,
        .param_types = {signature.params.begin(), signature.params.end()}};
    const bool ctor = f->flags & sema::decl_flag::constructor;
    const bool dtor = f->flags & sema::decl_flag::destructor;
    const bool function_try = ps_.is(lex::Tk::kw_try);
    if (function_try) {
      s_.check_exception_construct(ps_.pos(), lex::Tk::kw_try);
      ps_.bump();
    }
    ConstructorInitializers inits;
    if (ctor && ps_.is(lex::Tk::colon)) inits = mem_initializers();
    std::optional<ast::ChildList> handlers;
    // [except.pre]: the function-try-block's handlers around its protected region.
    const auto function_try_block = [&](Ex body) -> Ex {
      if (!body.ok() || !handlers) return {};
      const Ex trial = s_.node(ast::TryBlock{sema::Sema::at(body, 0), *handlers, ctor || dtor}, 0, ps_.pos());
      const ast::Child statements[] = {sema::Sema::at(trial, 0)};
      return s_.node(ast::Compound{b_.list(statements)}, 0, ps_.pos());
    };
    const bool defaulted = p_->defaulted_body(k_);
    if (defaulted && p_->defaulted_comparison(f->entity)) {
      if (inst_) static_cast<AtInstantiation&>(*q_).adl_at_instantiation = true;
      if (s_.ins().names.spelling(p_->world().entities.rec(f->entity).name) == "operator<=>") {
        root = defaulted_three_way_body(*f, param_locals);
      } else {
        // [class.compare.default]: the implicit definition of a defaulted comparison that is
        // not deleted, `return x == y;` as [class.eq] expands it.
        if (auto result = p_->defaulted_comparison_result(s_, *f, param_locals); result && result->ok()) {
          Ex ret = s_.node(ast::Return{sema::Sema::at(*result, 0)}, 0, 0);
          root = s_.node(ast::Compound{b_.list(std::vector<ast::Child>{sema::Sema::at(ret, 0)})}, 0, 0);
        }
      }
    } else if (defaulted && (ctor || (f->flags & sema::decl_flag::destructor))) {
      root = s_.node(ast::Compound{b_.list(std::vector<ast::Child>{})}, 0, 0);
    } else if (defaulted && s_.ins().names.spelling(p_->world().entities.rec(f->entity).name) == "operator=") {
      root = p_->copy_assignment_body(s_, s_.current_class, s_.local_ref(param_locals.front(), 0, 0), false);
    } else if (defaulted && keeps && p_->defaulted_comparison_body(k_)) {
      // A class template's defaulted comparison is synthesized per specialization (#295).
    } else if (!ps_.is(lex::Tk::l_brace)) {
      // A failed class keeps its written comparison declaration without completing its body.
      const bool failed_comparison = defaulted && p_->failed_class_assertions_.contains(s_.current_class) &&
          s_.ins().names.spelling(p_->world().entities.rec(f->entity).name) == "operator==";
      if (function_try) ps_.expect(lex::Tk::l_brace);
      else if (!failed_comparison) ps_.unsupported(ps_.pos());
    } else {
      ps_.dependent_decay_copy_body = function_template && !inst_;
      if (function_try) s_.enter_try_body();
      root = ps_.compound_statement(/*barrier=*/function_try);
      if (function_try) {
        s_.leave_try_body();
        handlers = ps_.exception_handlers(0, ctor);
        // [dcl.fct.def.coroutine]/5: a coroutine's replacement body holds its whole function-body,
        // handlers included. A constructor or destructor wraps its subobject work below instead.
        if (!ctor && !dtor) root = function_try_block(root);
      }
      ps_.dependent_decay_copy_body = false;
      if (!ps_.at_end()) s_.diag(ps_.pos(), sema::Diag::unexpected_token, ps_.kind());
      s_.check_labels();  // labels have function scope ([stmt.label]/2)
      root = s_.finish_coroutine(root, ps_.pos());
      // No return statement deduces the placeholder as `return;` would ([dcl.type.auto.deduct]/2).
      if (root.ok() && s_.deduces_return() && !s_.return_deduced() && !s_.return_seen() && !templated_pattern())
        if (!s_.deduce_return(nullptr, ps_.pos() > 0 ? ps_.pos() - 1 : 0)) root = {};
    }
    s_.pop_scope();
    if (root.ok() && (dtor || (ctor && !inits.delegation)) && !check_subobject_destructors(root.begin)) root = {};
    if (root.ok() && ctor) {
      if (defaulted && !param_locals.empty()) {
        const QualType parameter = p_->world().ins.seqs.at(f->params, 0).type;
        const bool move = s_.types().rec(s_.types().canonical(parameter)).rvalue_ref;
        Ex source = s_.local_ref(param_locals.front(), 0, 0);
        if (move) source = s_.static_cast_to(source, parameter, 0);
        root = p_->copy_constructor_body(s_, s_.current_class, source, root, move);
      } else {
        root = constructor_body(std::move(inits), root);
      }
    }
    if (root.ok() && dtor) root = destructor_body(s_, s_.current_class, root, templated_pattern());
    // [except.pre]: the protected region includes construction or destruction of subobjects.
    if (function_try && (ctor || dtor)) root = function_try_block(root);
  }
  std::vector<ast::LocalRec> locals(s_.locals().begin(), s_.locals().end());
  // A template's definition demands nothing; its instantiations do. What it keeps for them is
  // which calls were dependent ([temp.dep.candidate]) and its pack expansions (ast.md §6.4).
  std::vector<sema::Expansion> none;
  std::vector<u32> no_calls;
  if (at_->named_pending_member && !s_.has_error_since(0))
    s_.diag(0, sema::Diag::incomplete_type, s_.types().class_type(s_.current_class));
  // A body with generic lambdas keeps its expansions too: their specializations expand them.
  const bool keep_expansions = keeps || s_.has_generic_lambdas();
  const bool deduced = f && s_.return_deduced() && !keeps;
  ast::BodySema v{root.id, b_.seq(std::span<const ast::LocalRec>(locals)), expansion_list(b_, keep_expansions ? s_.expansions : none),
                  b_.seq(std::span<const u32>(keeps ? s_.dependent_calls : no_calls)),
                  deduced ? s_.with_return(f->type, s_.return_type()) : s_.builtin(sema::Builtin::void_), u8(deduced),
                  b_.seq(std::span<const ast::ClosureDef>(s_.closures)),
                  b_.seq(std::span<const ast::TemplateTypeSpelling>(s_.template_type_spellings))};
  out_.value = b_.commit(v);
  s_.check_enclosing_locals(out_.value.tree, root.begin);
  // A dependent invocation in a constexpr template can supply its immediate context
  // when the function specializes. Its instantiated body checks the addresses.
  if (!keeps || !f || !(f->flags & sema::decl_flag::constexpr_))
    s_.check_immediate_addresses(out_.value.tree, root.begin);
  p_->generated_closure_members(out_.value.closures, k_, begin());
  if (!keeps) out_.demands = std::move(s_.demands);
  return std::move(out_);
}

auto BodyAnalysis::implicit_default_constructor(const ast::DeclSema& ctor) -> Result<ast::BodySema> {
  at_->own_class_complete = true;
  if (inst_) {
    for (auto& head : p_->enclosing_heads(k_)) s_.template_scopes.push_back(std::move(head));
    if (it_->kind == ItemKind::class_def)
      s_.template_scopes.push_back(p_->world().ins.seqs.elements(p_->world().ins.seqs.at(p_->item_sema(k_).value.decls, 0).template_params));
    s_.template_args = inst_->args;
  }
  s_.current_class = p_->world().entities.rec(ctor.entity).scope;
  s_.current_function = ctor.entity;
  s_.in_function_body = true;
  s_.function_inline = true;
  s_.this_type = p_->this_type(ctor);
  s_.push_scope();
  ConstructorInitializers inits;
  if (const auto inherited = p_->inherited_ctor_targets_.find(ctor.entity);
      inherited != p_->inherited_ctor_targets_.end()) {
    // [class.inhctor.init]/1: the base is initialized from the parameters, each forwarded as the
    // inherited constructor's own parameter would be.
    sema::Types& types = s_.types();
    std::vector<Ex> args;
    for (const ast::ParamSema& param : p_->world().ins.seqs.elements(ctor.params)) {
      s_.declare_local(param.name, param.type, sema::local_flag::parameter, 0, false);
      const Ex name = s_.name_expr(param.name, 0, 0);
      args.push_back(s_.static_cast_to(name, types.is_reference(param.type) ? param.type : types.rvalue_ref(param.type), 0));
    }
    const auto& target = inherited->second;
    const auto init_base = [&](EntityId base, EntityId callee) -> Ex {
      const QualType bt = types.class_type(base);
      if (p_->inheriting_constructor_omits_parameters(callee)) {
        // The complete object initializes the inherited virtual subobject. This base-object
        // entry initializes its remaining subobjects without forwarding those arguments.
        if (p_->inheriting_constructor_deleted(callee)) {
          s_.diag(0, Diag::deleted_constructor, bt);
          return {};
        }
        const sema::ExprInfo info{bt, ast::ValueCategory::prvalue, 0};
        return s_.node(ast::CtorCall{info, callee, 0, b_.list({})}, 0, 0, info);
      }
      const auto* record = p_->classes_.find(base);
      s_.inherited_target_ = {callee, target.origin};
      return s_.construct(bt, args, 0, 0, sema::Construction::direct,
                          record && record->dynamic ? sema::ConstructorDestination::polymorphic_base
                                                    : sema::ConstructorDestination::object);
    };
    const sema::ClassRec& rec = p_->classes_.rec(s_.current_class);
    for (const auto& [base, callee] : target.direct_bases) {
      const auto direct = std::ranges::find(rec.bases, base, &sema::BaseRec::cls);
      inits.subobjects.emplace(u32(rec.fields.size() + (direct - rec.bases.begin())), init_base(base, callee));
    }
    if (!target.virtual_bases.empty() && !rec.vbase_layout) s_.diag(0, Diag::not_supported, Tk::kw_using);
    else for (const auto& [base, callee] : target.virtual_bases)
      inits.subobjects.emplace(virtual_base_initializer_key(rec, base), init_base(base, callee));
  }
  Ex body = s_.node(ast::Compound{b_.list({})}, 0, 0);
  Ex root = constructor_body(std::move(inits), body);
  s_.pop_scope();
  if (s_.has_error_since(0)) root = {};  // a deleted constructor (`validate_dynamic_constructors`)
  std::vector<ast::LocalRec> locals(s_.locals().begin(), s_.locals().end());
  std::vector<sema::Expansion> none;
  out_.value = b_.commit(ast::BodySema{root.ok() ? root.id : NodeId::none, b_.seq(std::span<const ast::LocalRec>(locals)),
                                       expansion_list(b_, none), b_.seq(std::span<const u32>{}),
                                       s_.builtin(sema::Builtin::void_), 0,
                                       b_.seq(std::span<const ast::ClosureDef>(s_.closures))});
  out_.demands = std::move(s_.demands);
  return std::move(out_);
}

auto BodyAnalysis::generic_body() -> Result<ast::BodySema> {
  const Program::GenericInst& gi = *generic_;
  p_->running_bodies_.push_back({gi.spec, k_, inst_});
  struct Pop {
    Program* p;
    ~Pop() { p->running_bodies_.pop_back(); }
  } pop{p_};
  std::set<std::size_t> depths{0};
  for (std::size_t d : gi.g.const_depths) depths.insert(d);
  for (std::size_t d : gi.g.alias_depths) depths.insert(d);
  for (const auto& u : gi.g.usings) depths.insert(u.depth);
  for (const auto& u : gi.g.using_enums) depths.insert(u.depth);
  for (const auto& pack : gi.g.pack_extents) depths.insert(pack.depth);
  const std::size_t const_count = std::min(gi.g.consts.size(), gi.g.const_values.size());
  for (std::size_t d : depths) {
    s_.push_scope();
    for (std::size_t i = 0, next = 0; i < gi.g.pack_extents.size(); next += gi.g.pack_extents[i++].count) {
      const ast::PackExtentRec& pack = gi.g.pack_extents[i];
      if (pack.depth != d) continue;
      s_.replay_pack_extent(pack.name, pack.count);
      // Its elements, when their types are known: the lambda's captures of them, or their types
      // in unevaluated operands.
      if (next + pack.count > gi.g.pack_types.size()) continue;
      const std::span<const QualType> types(gi.g.pack_types.data() + next, pack.count);
      if (std::ranges::none_of(types, [&](QualType t) { return t == s_.builtin(sema::Builtin::dependent); }))
        s_.replay_pack_elements(pack.name, types);
    }
    for (std::size_t i = 0; i < gi.g.aliases.size(); ++i)
      if ((i < gi.g.alias_depths.size() ? gi.g.alias_depths[i] : 0) == d) {
        if (i < gi.g.alias_is_tag.size() && gi.g.alias_is_tag[i])
          s_.local_class_tag(gi.g.aliases[i].first, gi.g.aliases[i].second, 0);
        else s_.local_type_alias(gi.g.aliases[i].first, gi.g.aliases[i].second, 0);
      }
    for (const auto& u : gi.g.usings)
      if (u.depth == d) s_.replay_block_using(u.name, u.decls, u.type_index);
    for (const auto& u : gi.g.using_enums)
      if (u.depth == d) s_.replay_block_using_enum(u.enumeration);
    // Innermost first in `consts`: reverse keeps declaration order at the same depth.
    for (std::size_t i = const_count; i-- > 0;)
      if ((i < gi.g.const_depths.size() ? gi.g.const_depths[i] : 0) == d) {
        u32 l = s_.declare_local(gi.g.consts[i].name, gi.g.consts[i].type, 0, 0, false);
        const ConstId value = gi.g.const_values[i];
        if (value == ConstId::none) continue;
        if (s_.types().is_reference(gi.g.consts[i].type) && s_.ins().values.is<ast::VEntity>(value))
          s_.set_local_constant_referent(l, s_.ins().values.get<ast::VEntity>(value).entity);
        else
          s_.set_local_value(l, value);
      }
  }
  if (!gi.g.expansions.empty() || gi.g.part) s_.expansions_override = &gi.g.expansions;
  s_.open_generic(gi.g, gi.spec, gi.spec_type, gi.args);
  ps_.seek(it_->begin + begin() + gi.g.body_begin);
  Ex body = ps_.compound_statement();
  auto r = s_.close_generic(body, ps_.pos());
  s_.check_labels();
  for (std::size_t i = 0; i < depths.size(); ++i) s_.pop_scope();
  Ex root;
  // A coroutine's root is its CoroutineBody, as for any function (docs/design/coroutines.md).
  if (r && body.ok())
    root = s_.as<ast::CoroutineBody>(body)
               ? body
               : s_.node(ast::Compound{b_.list(std::vector<ast::Child>{sema::Sema::at(body, 0)})}, 0, body.end);
  std::vector<ast::LocalRec> locals = r ? r->locals : std::vector<ast::LocalRec>{};
  std::vector<sema::Expansion> none;
  // Its own generic lambdas' specializations named elsewhere expand what they recorded.
  out_.value = b_.commit(ast::BodySema{root.id, b_.seq(std::span<const ast::LocalRec>(locals)),
                                       expansion_list(b_, s_.has_generic_lambdas() ? s_.expansions : none),
                                       b_.seq(std::span<const u32>{}), r ? r->type : s_.builtin(sema::Builtin::void_), u8(r.has_value()),
                                       b_.seq(std::span<const ast::ClosureDef>(s_.closures))});
  s_.check_immediate_addresses(out_.value.tree, root.begin);
  p_->generated_closure_members(out_.value.closures, k_, begin());
  out_.demands = std::move(s_.demands);
  return std::move(out_);
}

auto BodyAnalysis::mem_initializers() -> ConstructorInitializers {
  ConstructorInitializers r;
  const sema::ClassRec& rec = p_->classes_.rec(s_.current_class);
  QualType ct = s_.types().class_type(s_.current_class);
  bool seen_initializer = false;
  bool reported_mixed = false;
  bool names_base_pack = false;  // whether the last mem-initializer-id is a pack of base classes
  bool skipped = false;          // whether the last mem-initializer was skipped after an error
  // One mem-initializer: false when the list cannot be read further.
  const auto one = [&]() -> bool {
    // [class.base.init]/1-2: a mem-initializer-id is an identifier or a class-or-decltype, whose
    // nested-name-specifier, such as `n::L::facet` or `a::B<T>`, names a base by its qualified name.
    const bool qualified = ps_.qualified_type_ahead();
    if (!ps_.is(Tk::identifier) && !qualified) {
      s_.diag(ps_.pos(), Diag::expected_unqualified_id);
      if (r.delegation) r.delegation.emplace();
      return false;
    }
    const bool had_initializer = std::exchange(seen_initializer, true);
    u32 at = ps_.pos();
    NameId n = qualified ? s_.no_name() : ps_.name_of(ps_.tok());
    names_base_pack = false;
    skipped = false;
    // A qualified name names no member: a member's mem-initializer-id is an identifier.
    u32 field = qualified ? u32(rec.fields.size()) : 0;
    while (field < rec.fields.size() && rec.fields[field].name != n) ++field;
    // A variant member of an anonymous union of the class ([class.base.init]/2).
    std::optional<u32> variant;
    for (u32 j = 0; !qualified && field == rec.fields.size() && j < rec.fields.size(); ++j) {
      if (!s_.anonymous_union_field(rec.fields[j])) continue;
      const sema::ClassRec& u = p_->classes_.rec(s_.types().class_of(rec.fields[j].type));
      for (u32 k = 0; k < u.fields.size(); ++k)
        if (u.fields[k].name == n) {
          field = j;
          variant = k;
        }
    }
    std::optional<QualType> type;
    std::optional<QualType> named;
    // [class.base.init]/2: a class-or-decltype may be a simple-template-id, such as `B<T>` for
    // a base or, with the class's own template ([temp.local]/1), the constructor's class.
    const bool template_id =
        !qualified && field == rec.fields.size() && ps_.kind(1) == Tk::less && s_.names_type_template(n);
    if (qualified) {
      const std::size_t diags = s_.diag_count();
      auto q = ps_.qualified_type(0, /*checked=*/true);
      if (!q) {
        if (s_.diag_count() == diags) s_.diag(at, Diag::expected_type_specifier);
        // Past the name, to its initializer.
        while (!ps_.at_end() && !ps_.is(Tk::l_paren) && !ps_.is(Tk::l_brace)) {
          const u32 k = ps_.is(Tk::less)                                         ? ps_.past_template_args(0)
                        : ps_.is(Tk::kw_decltype) && ps_.kind(1) == Tk::l_paren ? ps_.past_parentheses(1)
                                                                                 : 1;
          for (u32 j = 0; j < std::max(k, 1u); ++j) ps_.bump();
        }
        skip_mem_initializer();
        skipped = true;
        return true;
      }
      named = q->first;
      ps_.take_qualified(q->second);
    } else if (template_id) {
      named = ps_.class_template_type();
      if (!named) {
        skip_mem_initializer();
        skipped = true;
        return true;
      }
    } else {
      ps_.bump();
    }
    auto destination = sema::ConstructorDestination::object;
    // A dependent mem-initializer-id, such as a base that is a template parameter or a pack's
    // element ([temp.dep.type]), names its base only in an instantiation, which checks it.
    bool dependent_target = false;
    if (variant) {
      type = p_->classes_.rec(s_.types().class_of(rec.fields[field].type)).fields[*variant].type;
    } else if (field < rec.fields.size()) {
      type = rec.fields[field].type;
    } else {
      // [class.base.init]/2: a direct base or the constructor's class, ignoring parameters.
      if (!template_id && !qualified) named = s_.class_name(n, false, true, at, /*search_locals=*/false);
      if (named && s_.types().is_class(*named)) {
        EntityId cls = s_.types().class_of(*named);
        auto base = std::ranges::find(rec.bases, cls, &sema::BaseRec::cls);
        if (cls == s_.current_class) {
          type = ct;
          destination = sema::ConstructorDestination::delegation;
        } else if (base != rec.bases.end() && !base->virtual_ && rec.vbase_layout &&
                   std::ranges::contains(rec.vbase_layout->virtual_bases, cls)) {
          // [class.base.init]/2: it names both a direct nonvirtual base and a virtual base (#2511).
          s_.diag(at, Diag::ambiguous_base, *named, ct);
          skip_mem_initializer();
          skipped = true;
          return true;
        } else if (base != rec.bases.end()) {
          type = s_.types().class_type(base->cls);
          field = u32(rec.fields.size() + (base - rec.bases.begin()));
          if (const auto* record = p_->classes_.find(cls); rec.bases.size() == 1 && record && record->polymorphic)
            destination = sema::ConstructorDestination::polymorphic_base;
        } else if (const auto virtual_base = rec.vbase_layout ? std::ranges::find(rec.vbase_layout->virtual_bases, cls)
                                                               : std::vector<EntityId>::const_iterator{};
                   rec.vbase_layout && virtual_base != rec.vbase_layout->virtual_bases.end()) {
          // [class.base.init]/2: or a virtual base, which the most derived class initializes (/7).
          type = s_.types().class_type(cls);
          field = u32(rec.fields.size() + rec.bases.size() + (virtual_base - rec.vbase_layout->virtual_bases.begin()));
        } else if (s_.types().is_dependent(*named) || (!inst_ && p_->has_dependent_base_pattern(s_.current_class))) {
          // A dependent specialization, such as `B<T>` for a base `B<T>`, is checked in an
          // instantiation, where it names its base ([temp.dep.type]). So is a nondependent class
          // while the class has a dependent base: `n::B<int>` names the base `n::B<T>` of the
          // specialization for `int`.
          type = *named;
          dependent_target = true;
        }
      } else if (named && s_.types().is_dependent(*named)) {
        type = *named;
        dependent_target = true;
      }
      if (const ast::TemplateParamSema* p = qualified ? nullptr : s_.template_param(n); named && p && p->pack)
        names_base_pack = true;
      // `L<Is, Ts>(…)...` (or `n::L<Is, Ts>(…)...`) for a base-specifier `L<Is, Ts>...`: a dependent
      // class name whose template arguments name the packs ([class.base.init]/15,
      // [temp.variadic]/5). The expansion's packs are checked below, and each element names its
      // direct base in the instantiation.
      if ((template_id || qualified) && dependent_target && s_.types().is_dependent(*named)) names_base_pack = true;
    }
    const bool delegates = destination == sema::ConstructorDestination::delegation;
    if (r.delegation || (delegates && had_initializer)) {
      if (!std::exchange(reported_mixed, true)) s_.diag(at, Diag::delegating_initializer_not_alone);
      r.delegation.emplace();
      skip_mem_initializer();
      skipped = true;
      return true;
    }
    if (!type) {
      // A class that is no direct base, such as a pack's element, is named by its type.
      if (named && (qualified || s_.types().is_class(*named))) s_.diag(at, Diag::not_direct_base, *named, ct);
      else s_.diag(at, Diag::no_member, n, ct);
      skip_mem_initializer();
      skipped = true;
      return true;
    }
    if (delegates) r.delegation.emplace();
    QualType ft = *type;
    Ex init;
    if (ps_.is(Tk::l_brace)) {
      auto list = ps_.braced_init_list();
      init = destination == sema::ConstructorDestination::object
                 ? s_.list_init(ft, *list)
                 : s_.construct_from_list(ft, *list, sema::Construction::direct_list, destination);
    } else {
      u32 open = ps_.pos();
      if (!ps_.expect(Tk::l_paren)) return false;
      std::vector<Ex> args;
      // Each initializer-clause of the expression-list may be a pack expansion
      // ([class.base.init]/1, [temp.variadic]/5), as a call's arguments are. An expansion whose
      // packs are not bound yet leaves the number of arguments unknown, and a dependent type
      // leaves the kind of initialization unknown: the initializer stays dependent, and the
      // instantiation checks the expanded arguments.
      bool unexpanded = false;
      if (!ps_.is(Tk::r_paren))
        do
          for (const Ex& x : ps_.expandable([&] { return ps_.assignment_expression(); }, nullptr, &unexpanded))
            args.push_back(x);
        while (ps_.accept(Tk::comma));
      if (!ps_.expect(Tk::r_paren)) return false;
      if (unexpanded || s_.types().is_dependent(ft)) {
        if (std::ranges::all_of(args, [](const Ex& a) { return a.ok(); })) init = s_.dependent_node(args, open, ps_.pos());
      } else if (destination != sema::ConstructorDestination::object) {
        init = s_.construct(ft, std::move(args), open, ps_.pos(), sema::Construction::direct, destination);
      } else if (s_.types().is_class(ft)) {
        init = s_.has_user_ctors(ft) || args.size() != 1 ? s_.construct(ft, std::move(args), open, ps_.pos())
                                                          : s_.convert(args[0], ft, open);
      } else if (args.empty()) {
        init = s_.value_init(ft, open, ps_.pos());
      } else if (args.size() > 1) {
        s_.diag(open, Diag::too_many_initializers, ft);
      } else {
        init = s_.convert(args[0], ft, open);  // a reference binds ([dcl.init.ref])
      }
    }
    if (dependent_target) {
      r.dependent_bases = true;
      return true;
    }
    // [class.base.init]/8: the member cannot bind to a temporary or to its subobject.
    if (init.ok() && s_.types().is_reference(ft) && s_.compatibility() != ast::Compatibility::gcc &&
        !s_.check_binding_lifetime(init, false, at))
      init = {};
    if (delegates) r.delegation = init;
    else if (variant) {
      // [class.base.init]/5: at most one variant member of a union is initialized.
      if (const auto prior = r.variants.find(field); prior != r.variants.end())
        prior->second.first == *variant ? s_.diag(at, Diag::redeclared_member, n)  // [class.base.init]/3
                                        : s_.diag(at, Diag::too_many_initializers, rec.fields[field].type);
      r.variants[field] = {*variant, init};
    } else {
      if (r.subobjects.contains(field)) s_.diag(at, Diag::redeclared_member, n);  // [class.base.init]/3
      r.subobjects[field] = init;
    }
    return true;
  };
  ps_.bump();
  do {
    // A mem-initializer followed by `...` is a pack expansion ([class.base.init]/15,
    // [temp.variadic]/5): `Bs(args)...` initializes each base of the pack. The definition
    // records its packs; an instantiation reads it once for each element, with the packs bound
    // to that element, as an expandable operand is read.
    const u32 begin = ps_.pos();
    const u32 start = ps_.index();
    if (const sema::Expansion* x = s_.expansion_at(begin)) {
      const sema::Expansion e = *x;
      const std::size_t before = s_.diag_count();
      auto n = s_.expansion_length(e, begin);
      if (!n && s_.diag_count() != before) {  // packs of different lengths, diagnosed
        ps_.seek(start + (e.end - begin));
        if (!ps_.expect(Tk::ellipsis)) return r;
        continue;
      }
      if (n) {
        for (std::size_t i = 0; i < *n; ++i) {
          ps_.seek(start);
          s_.begin_pattern();
          s_.push_frame(e.packs, u32(i));
          const bool ok = one();
          s_.pop_frame();
          s_.end_element(e.packs);
          if (!ok) return r;
        }
        ps_.seek(start + (e.end - begin));
        if (!ps_.expect(Tk::ellipsis)) return r;
        continue;
      }
    }
    s_.begin_pattern();
    const bool ok = one();
    const u32 ellipsis = ps_.pos();
    const bool expanded = ok && !skipped && ps_.is(Tk::ellipsis);
    const auto packs = s_.end_pattern(expanded, begin, ellipsis);
    if (!ok) return r;
    if (skipped) ps_.accept(Tk::ellipsis);  // its error is reported
    if (expanded) {
      ps_.bump();
      // [class.base.init]: the expansion initializes the bases a pack expansion in the
      // base-specifier-list specifies, so its mem-initializer-id names that pack of bases.
      if (packs.empty()) s_.diag(ellipsis, Diag::expansion_without_pack);
      else if (!names_base_pack) s_.diag(begin, Diag::mem_initializer_expansion_not_base_pack);
    }
  } while (ps_.accept(Tk::comma));
  return r;
}

void Program::check_delegation_cycles(u32 first, u32 group_end) {
  // [class.base.init]/6: an indirect cycle is ill-formed with no required diagnostic.
  // GCC diagnoses only a direct self-delegation, which is checked while choosing the target.
  if (compatibility() == ast::Compatibility::gcc) return;
  struct Edge {
    EntityId target;
    u32 item;
    u32 offset;
    bool instantiated;
  };
  std::map<EntityId, Edge> edges;
  std::vector<EntityId> roots;
  const auto remember = [&](EntityId constructor, u32 item, const Result<ast::BodySema>& body,
                            bool instantiated) {
    const auto& nodes = w_->ins.ast;
    if (body.value.tree == NodeId::none || !sema::no_errors(body.diags) ||
        !nodes.is<ast::Compound>(body.value.tree)) return false;
    const auto stmts = nodes.children(nodes.get<ast::Compound>(body.value.tree).stmts);
    if (stmts.empty() || !nodes.is<ast::DelegatingInit>(stmts.front().id)) return false;
    const ast::Child call = nodes.get<ast::DelegatingInit>(stmts.front().id).call;
    if (call.id == NodeId::none || !nodes.is<ast::CtorCall>(call.id)) return false;
    const EntityId target = nodes.get<ast::CtorCall>(call.id).ctor;
    if (target == EntityId::none || target == constructor) return false;
    const items::Item& source = items_->items[item];
    edges.emplace(constructor, Edge{target, item, source.body_begin - source.begin + stmts.front().at, instantiated});
    return true;
  };
  for (u32 item = first; item < group_end; ++item) {
    if (!body_cells_[item] || !item_cells_[item]) continue;
    const auto decls = item_cells_[item]->value.decls;
    if (w_->ins.seqs.size(decls) == 0) continue;
    const EntityId function = w_->ins.seqs.at(decls, 0).entity;
    if (function != EntityId::none && w_->entities.rec(function).kind == sema::EntityKind::constructor &&
        !templated_body(item) && remember(function, item, *body_cells_[item], false)) roots.push_back(function);
  }
  for (const Instance* in : instance_order_)
    if (!in->failed && w_->entities.rec(in->spec).kind == sema::EntityKind::constructor &&
        remember(in->spec, in->item, in->body, true)) roots.push_back(in->spec);

  // Ordinary out-of-class definitions may belong to different incremental groups. The group
  // containing the last edge of a cycle reads the earlier definitions and reports it once.
  const auto successor = [&](EntityId ctor) -> const Edge* {
    if (auto already = edges.find(ctor); already != edges.end()) return &already->second;
    // The END worklist discovered every reached constructor instance and its edges.
    if (member_patterns_.contains(std::to_underlying(ctor)) || w_->entities.rec(ctor).templ != EntityId::none)
      return nullptr;
    ensure_declared(ctor, group_end - 1);
    const auto found = definitions_.find(std::to_underlying(ctor));
    if (found == definitions_.end() || declared_at(found->second) >= group_end || !member_body_ready(found->second))
      return nullptr;
    if (!remember(ctor, found->second, analyze_body(found->second), false)) return nullptr;
    return &edges.at(ctor);
  };
  // A constructor has at most one successor. Mark the current path with its root so a tail into
  // a previously checked path is distinct from an edge that closes a new cycle.
  std::map<EntityId, EntityId> visited;
  for (EntityId root : roots) {
    if (visited.contains(root)) continue;
    EntityId ctor = root;
    for (;;) {
      const auto [prior, inserted] = visited.emplace(ctor, root);
      if (!inserted) {
        if (prior->second == root && edges.contains(ctor)) {
          const Edge* last = &edges.at(ctor);
          bool instantiated = last->instantiated;
          for (EntityId member = last->target; member != ctor; member = edges.at(member).target) {
            const Edge& edge = edges.at(member);
            instantiated |= edge.instantiated;
            if (std::pair{edge.item, edge.offset} > std::pair{last->item, last->offset}) last = &edge;
          }
          if (instantiated || declared_at(last->item) >= first) {
            const engine::Diagnostic diagnostic{{std::to_underlying(id(last->item)), last->offset},
                sema::diag_id(sema::Diag::indirect_delegating_constructor_cycle), {}};
            if (!std::ranges::contains(end_diags_, diagnostic)) end_diags_.push_back(diagnostic);
          }
        }
        break;
      }
      const Edge* edge = successor(ctor);
      if (!edge) break;
      ctor = edge->target;
    }
  }
}

auto BodyAnalysis::constructor_body(ConstructorInitializers inits, Ex body) -> Ex {
  std::vector<ast::Child> stmts;
  const sema::ClassRec& rec = p_->classes_.rec(s_.current_class);
  if (inits.delegation) {
    const Ex& init = *inits.delegation;
    if (!init.ok()) return {};
    Ex delegate = s_.node(ast::DelegatingInit{sema::Sema::at(init, init.begin)}, init.begin, init.end);
    stmts.push_back(sema::Sema::at(delegate, 0));
    stmts.push_back(sema::Sema::at(body, 0));
    return s_.node(ast::Compound{b_.list(stmts)}, 0, body.end);
  }
  if (rec.union_ && inits.subobjects.size() > 1) {
    s_.diag(body.begin, Diag::too_many_initializers, s_.types().class_type(s_.current_class));
    return {};
  }
  // [class.base.init]/13: the virtual bases first, in inheritance graph order, then the direct
  // nonvirtual bases in declaration order. A base-object constructor skips the virtual ones (#1780).
  // `key` is the base's mem-initializer key.
  const auto base_init = [&](EntityId base, u32 key, bool virtual_) {
    const QualType bt = s_.types().class_type(base);
    Ex init;
    if (auto it = inits.subobjects.find(key); it != inits.subobjects.end()) {
      init = it->second;
    } else if (inits.dependent_bases) {
      return;
    } else if (const auto* record = p_->classes_.find(base); record && record->polymorphic) {
      if (!record->dynamic) {
        s_.check_polymorphic_base_default_init(bt, 0);
        return;
      }
      init = s_.construct(bt, {}, 0, 0, sema::Construction::default_init, sema::ConstructorDestination::polymorphic_base);
    } else {
      init = s_.default_init(bt, 0, 0);
    }
    if (!init.ok()) return;
    Ex stmt = s_.node(ast::MemberInit{~0u, bt, {init.id, 0}, ~0u, u32(virtual_)}, init.begin, init.end);
    stmts.push_back(sema::Sema::at(stmt, 0));
  };
  if (rec.vbase_layout)
    for (const EntityId base : rec.vbase_layout->construction_order)
      base_init(base, virtual_base_initializer_key(rec, base), true);
  for (std::size_t i = 0; i < rec.bases.size(); ++i)
    if (!rec.bases[i].virtual_ || !rec.vbase_layout) base_init(rec.bases[i].cls, u32(rec.fields.size() + i), false);
  for (u32 i = 0; i < rec.fields.size(); ++i) {
    const sema::FieldRec& f = rec.fields[i];
    Ex init;
    if (auto v = inits.variants.find(i); v != inits.variants.end()) {
      // The variant member its mem-initializer names, in the anonymous union `f` ([class.union.anon]).
      const Ex& value = v->second.second;
      if (!value.ok()) continue;
      const sema::FieldRec& member = p_->classes_.rec(s_.types().class_of(f.type)).fields[v->second.first];
      stmts.push_back({s_.node(ast::MemberInit{i, member.type, {value.id, 0}, v->second.first}, 0, 0).id, 0});
      continue;
    }
    if (auto it = inits.subobjects.find(i); it != inits.subobjects.end()) init = it->second;
    else if (rec.union_ && (!inits.subobjects.empty() || !f.dmi)) continue;
    // [class.base.init]/9: an anonymous union member is not initialized, unless one of its variant
    // members has a default member initializer (#2135).
    else if (s_.anonymous_union_field(f) &&
             !std::ranges::any_of(p_->classes_.rec(s_.types().class_of(f.type)).fields, &sema::FieldRec::dmi))
      continue;
    // The early scalar value may have been folded before all class members were visible.
    else if (auto d = p_->dmi(f.entity)) {
      init = member_initializer(f, *d);
      // An explicitly defaulted constructor also uses this body for its exception specification.
      // Sema::construct checks its binding when the definition is required ([class.base.init]/13).
      if (s_.current_function != rec.defaulted_default_ctor && init.ok() && s_.types().is_reference(f.type) &&
          s_.compatibility() != ast::Compatibility::gcc &&
          !s_.check_binding_lifetime(init, false, init.begin))
        init = {};
    } else if (f.init != ConstId::none) init = s_.literal(sema::Types::unqualified(f.type), f.init, ast::ValueCategory::prvalue, 0, 0);
    else if (s_.types().is_reference(f.type)) s_.diag(0, Diag::reference_uninitialized);  // [class.base.init]/10
    else init = s_.default_init(f.type, 0, 0);
    if (!init.ok()) continue;
    if (rec.union_) {
      // [class.base.init]/12: the selected variant's destructor is potentially invoked. If a later
      // step throws, irgen destroys the completed variant ([except.ctor]/3).
      if (!s_.check_destructor_access(s_.types().innermost_array_element(f.type), init.begin)) return {};
    }
    stmts.push_back({s_.node(ast::MemberInit{i, f.type, {init.id, 0}}, 0, 0).id, 0});
  }
  stmts.push_back(sema::Sema::at(body, 0));
  return s_.node(ast::Compound{b_.list(stmts)}, 0, body.end);
}

}  // namespace ycxx::parse
