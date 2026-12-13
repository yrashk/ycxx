// Module implementation unit for ycxx.sema (Sema member function definitions).
// Kept out of actions.cppm so routine edits do not regenerate the ycxx.sema BMI.
module ycxx.sema;

import std;
import ycxx.ast;
import ycxx.engine;
import ycxx.fp;
import ycxx.ir;
import ycxx.interp;
import ycxx.lex;

namespace ycxx::sema {

auto Sema::invoker_tree(EntityId cls, EntityId member, QualType call_type, u32 at_) -> NodeId {
  TypeRec cr = types().rec(call_type);
  QualType ct = types().class_type(cls);
  ExprInfo li{ct, ValueCategory::prvalue, 0};
  Ex closure = node(ast::Lambda{li, cls, b_->list(std::vector<Child>{})}, at_, at_, li);
  Ex object = materialize(closure, ct, false);
  ExprInfo pi{types().pointer(ct), ValueCategory::prvalue, 0};
  Ex self = node(ast::Unary{pi, ast::UnaryOp::address_of, at(object, at_)}, at_, at_, pi);
  std::vector<Child> args;
  for (std::size_t i = 0; i < cr.params.size(); ++i) {
    QualType p = cr.params[i];
    ExprInfo ai{types().referee(p), ValueCategory::lvalue, 0};
    Ex a = node(ast::LocalRef{ai, u32(i)}, at_, at_, ai);
    if (!types().is_reference(p)) a = rvalue(a);
    args.push_back(at(a, at_));
  }
  ExprInfo ri = result_info(cr.inner);
  Ex call = node(ast::MemberCall{ri, member, at(self, at_), b_->list(args)}, at_, at_, ri);
  if (types().is_void(cr.inner)) {
    Ex st = node(ast::ExprStmt{at(call, at_)}, at_, at_);
    Ex ret = node(ast::Return{at(Ex{}, at_)}, at_, at_);
    return node(ast::Compound{b_->list(std::vector<Child>{at(st, at_), at(ret, at_)})}, at_, at_).id;
  }
  Ex ret = node(ast::Return{at(call, at_)}, at_, at_);
  return node(ast::Compound{b_->list(std::vector<Child>{at(ret, at_)})}, at_, at_).id;
}

auto Sema::generic_call(const MemberDeclRec& m, std::span<const TemplateArg> args, u32 at_, bool demand_definition,
                        std::optional<engine::DiagnosticRange> call) -> std::optional<GenericCall> {
  ast::DeclSema tmpl{};
  tmpl.entity = m.entity;
  tmpl.type = m.type;
  tmpl.kind = ast::DeclKind::function;
  tmpl.template_params = ins().intern_seq(std::span<const ast::TemplateParamSema>(m.head));
  auto st = templates().specialization_type(tmpl, args);
  if (!st) return std::nullopt;
  EntityId spec = specialization(tmpl, args, *st);
  // In a template's definition, its instantiation decides ([temp.dep.expr]/3).
  if (in_pattern()) return GenericCall{spec, with_return(*st, builtin(Builtin::dependent))};
  // In its own body, once a return statement deduced its type ([dcl.spec.auto.general]/11).
  if (!lambdas_.empty() && lambdas_.back().call == spec && return_deduced_) return GenericCall{spec, with_return(*st, return_type_)};
  const GenericClosure* known = nullptr;
  if (auto g = generic_closures_.find(std::to_underlying(m.entity)); g != generic_closures_.end()) known = &g->second;
  if (known && known->erroneous) return std::nullopt;  // its definition's errors say it
  // Its definition is required ([temp.inst]/8): emitted, and what it requires with it.
  if (demand_definition) {
    if (unevaluated && !types().has_placeholder(types().rec(*st).inner)) call.reset();
    demands.push_back({spec, ast::Loc{item_, loc_base_ + at_}, std::nullopt, call});
  }
  GenericBinding binding{template_args, current_function};
  FunctionTypeDeduction t = q_->generic_instance(spec, known, binding);
  if (!t.type) {
    const auto name = w_->entities.rec(m.entity).name;
    if (call && t.diagnosed_instance)
      emit_diagnostic({call->first, diag_id(Diag::auto_undeduced_dependency), {arg(name), arg(spec)}, call});
    else if (!t.diagnosed)
      diag(at_, Diag::auto_undeduced, name);
    return std::nullopt;
  }
  return GenericCall{spec, *t.type};
}

auto Sema::open_generic(const GenericClosure& g, EntityId spec, QualType spec_type, std::span<const TemplateArg> args) -> void {
  LambdaFrame f;
  // The template-heads around its definition, with their arguments, then its own. Rebuilt from
  // a `ClosureDef`, it has none: they are the enclosing specialization's, which this analysis of
  // its body already has.
  f.outer_scopes = template_scopes;
  f.outer_args = template_args;
  if (!g.scopes.empty() || !g.args.levels.empty()) {
    template_scopes = g.scopes;
    template_args = g.args;
  }
  template_scopes.push_back(g.head);
  u16 depth = g.head.empty() ? 0 : g.head[0].depth;
  if (template_args.levels.size() <= depth) template_args.levels.resize(depth + 1);
  template_args.levels[depth].assign(args.begin(), args.end());
  f.closure = g.closure;
  f.call = spec;
  f.call_type = spec_type;
  f.scope = spec;
  f.mutable_ = (g.flags & closure_flag::mutable_) != 0;
  f.static_ = (g.flags & closure_flag::static_call) != 0;
  QualType ct = types().class_type(g.closure);
  f.this_type = types().pointer(f.mutable_ ? ct : types().add_cv(ct, Cv::const_));
  if (const ClassRec* r = class_rec(g.closure)) f.fields = r->fields;
  for (u32 i = 0; i < f.fields.size() && i < g.captures.size(); ++i) f.fields[i].name = g.captures[i];
  for (u32 i = 0; i < f.fields.size(); ++i)
    if (f.fields[i].name == ins().names.intern("this")) {
      f.this_field = i;
      f.star_this = !types().is_pointer(f.fields[i].type);
    }
  // A captured constant read as a value is still its value, as in the definition (`add_capture`;
  // [basic.def.odr]/5, [expr.prim.lambda.capture]/11). Only the captures the definition recorded:
  // an init-capture of the same name is its own variable.
  for (const auto& [field, value] : g.const_fields)
    if (field < f.fields.size()) f.const_fields[field] = value;
  f.outer_locals = std::exchange(locals_, {});
  f.outer_values = std::exchange(local_values_, {});
  f.outer_referents = std::exchange(local_referents_, {});
  f.return_type = return_type_;
  f.declared_return = declared_return_;
  f.return_deduced = return_deduced_;
  f.return_seen = return_seen_;
  f.coroutine = std::exchange(coroutine_, std::nullopt);
  f.coroutine_function = std::exchange(coroutine_function, std::nullopt);
  f.first_return = std::exchange(first_return_, std::nullopt);
  f.handler_depth = std::exchange(handler_depth, 0);
  f.last_await_at = std::exchange(last_await_at, ~0u);
  f.last_await_keyword = last_await_keyword;
  f.no_return_deduction = std::exchange(no_return_deduction, 0);
  f.loop_depth = std::exchange(loop_depth, 0);
  set_return_type(types().rec(spec_type).inner);
  f.scope_base = scopes_.size();
  f.pack_base = param_pack_count();
  // The enclosing packs' elements `generic_body` declared again: those its definition captured
  // are those fields, which its body names through the pack, not by name.
  std::set<u32> element_fields;
  for (std::size_t i = 0, next = 0; i < g.pack_extents.size(); next += g.pack_extents[i++].count) {
    const ast::PackExtentRec& extent = g.pack_extents[i];
    const auto pack = find_param_pack(extent.name);
    if (pack == param_packs_.end() || pack->ctx != lambdas_.size() || pack->locals.size() != extent.count) continue;
    for (u32 e = 0; e < extent.count && next + e < g.pack_fields.size(); ++e)
      if (const u32 field = g.pack_fields[next + e]; field != uncaptured_element && field < f.fields.size()) {
        f.captures.push_back({pack->ctx, pack->locals[e], field});
        element_fields.insert(field);
      }
  }
  lambdas_.push_back(std::move(f));
  push_scope();
  guard_scope();
  // The parameters: a pack's elements are its specialization's parameters at its place
  // ([temp.variadic]/8).
  TypeRec r = types().rec(spec_type);
  TypeRec pat = types().rec(g.call_type);
  std::size_t elems = r.params.size() + 1 >= pat.params.size() ? r.params.size() + 1 - pat.params.size() : 0;
  std::vector<u32> param_locals;
  bool packs = false;
  for (std::size_t i = 0, k = 0; i < pat.params.size(); ++i) {
    NameId n = i < g.params.size() ? g.params[i] : no_name();
    if (types().kind(pat.params[i]) == TypeKind::pack_expansion) {
      declare_param_pack(n);
      for (std::size_t e = 0; e < elems && k < r.params.size(); ++e) declare_pack_element(n, r.params[k++]);
      packs = true;
      continue;
    }
    if (k < r.params.size()) param_locals.push_back(declare_local(n, r.params[k++], local_flag::parameter, 0, false));
  }
  coroutine_function = lambda_coroutine_function(std::move(param_locals), r.params, r.variadic, packs);
  const LambdaFrame& fr = lambdas_.back();
  for (u32 i = 0; i < fr.fields.size(); ++i)
    if (fr.fields[i].name != no_name() && (!fr.this_field || *fr.this_field != i) && !element_fields.contains(i))
      scopes_.back().push_back({fr.fields[i].name, capture_bit | i});
  for (const auto& [name, keys] : g.init_capture_packs) declare_init_capture_pack(name, keys);
}

auto Sema::generic_invoker(QualType from, QualType to, u32 at_, bool demand_definition) -> std::optional<GenericInvoker> {
  if (!types().is_class(from) || !types().is_pointer(to) || !types().is_function(types().pointee(to))) return std::nullopt;
  const EntityId closure = types().class_of(from);
  const ClassRec* record = class_rec(closure);
  if (!record || !record->closure || record->default_deleted) return std::nullopt;
  auto member = std::ranges::find_if(record->members, [&](const MemberDeclRec& m) {
    return m.is_template && m.name == ins().names.intern("operator()");
  });
  if (member == record->members.end()) return std::nullopt;
  const MemberDeclRec call_member = *member;
  ast::DeclSema parameter_pattern{};
  parameter_pattern.entity = call_member.entity;
  parameter_pattern.type = invoker_type(call_member.type);
  parameter_pattern.template_params = ins().intern_seq(std::span<const ast::TemplateParamSema>(call_member.head));
  parameter_pattern.constraints = w_->entities.rec(call_member.entity).lambda_constraints;
  const QualType target = types().pointee(to);
  // A nonthrowing invoker can also convert to a potentially throwing pointer.
  QualType deduction_target = types().rec(parameter_pattern.type).fn_noexcept ? with_noexcept(target) : target;
  auto args = templates().deduce_declaration(parameter_pattern, deduction_target, {}, /*address=*/true);
  if (!args || !constraints_satisfied(parameter_pattern, *args)) return std::nullopt;
  auto call = generic_call(call_member, *args, at_, demand_definition);
  if (!call) return std::nullopt;
  const QualType type = invoker_type(call->type);
  if (types().canonical(type) != types().canonical(target) && !types().function_pointer_conversion(type, target))
    return std::nullopt;
  return GenericInvoker{closure, *call, type, call_member.head, std::move(*args), call_member.is_static};
}

auto Sema::define_generic_invoker(const GenericInvoker& selected, u32 at_) -> EntityId {
  if (selected.static_call) return selected.call.spec;
  const auto closure = w_->entities.rec(selected.closure);
  const NameId name = ins().names.intern("__invoke");
  EntityRec declaration{EntityKind::function_template, name, invoker_type(closure.type), LangLinkage::cxx,
                        closure.linkage, {}, selected.closure};
  declaration.generic_invoker_head = invoker_head(selected.head);
  ast::DeclSema pattern{};
  pattern.entity = w_->entities.entity(std::move(declaration));
  const EntityId invoker = specialization(pattern, selected.args, selected.type);
  if (unevaluated || std::ranges::contains(closures, invoker, &ast::ClosureDef::invoker)) return invoker;

  std::vector<ast::LocalRec> locals;
  for (QualType parameter : types().rec(selected.type).params)
    locals.push_back({no_name(), parameter, EntityId::none, NodeId::none, local_flag::parameter});
  closure_locals.push_back(locals);
  closures.push_back({.closure = selected.closure, .call = EntityId::none, .call_type = selected.call.type,
                      .body = NodeId::none, .locals = b_->seq(std::span<const ast::LocalRec>(locals)),
                      .invoker = invoker, .conversion = EntityId::none,
                      .invoker_body = invoker_tree(selected.closure, selected.call.spec, selected.call.type, at_),
                      .conversion_body = NodeId::none, .begin = at_, .body_begin = at_, .end = at_,
                      .flags = closure_flag::generic_invoker, .template_params = {},
                      .consts = b_->seq(std::span<const ast::LocalRec>{}),
                      .const_values = {}, .captures = {}});
  return invoker;
}

auto Sema::define_closure_conversion(ClosureTarget invoker, u32 at_, std::span<const ast::TemplateParamSema> head) -> EntityId {
  const auto target = w_->entities.rec(invoker.entity);
  const NameId name = ins().names.intern(lex::conversion_function_name);
  const QualType pointer = types().pointer(invoker.type);
  const QualType type = types().function(pointer, {}, false, LangLinkage::cxx, Cv::const_, ast::RefQual::none, true);
  EntityId conversion;
  if (target.templ == EntityId::none) {
    conversion = w_->entities.entity({EntityKind::function, name, type, LangLinkage::cxx, target.linkage, {}, target.scope});
  } else {
    const auto source = w_->entities.rec(target.templ);
    // The ABI conversion type encodes the original invoker's dependent result and parameters.
    const auto closure = w_->entities.rec(target.scope);
    const auto source_type = closure.static_closure ? invoker_type(closure.type) : source.type;
    EntityRec pattern{EntityKind::function_template, name, source_type, LangLinkage::cxx, target.linkage, {}, target.scope};
    pattern.generic_invoker_head = closure.static_closure ? invoker_head(head) : source.generic_invoker_head;
    pattern.lambda_trailing_constraint = closure.lambda_trailing_constraint;
    ast::DeclSema declaration{};
    declaration.entity = w_->entities.entity(std::move(pattern));
    conversion = specialization(declaration, target.args, type);
  }
  if (std::ranges::contains(closures, conversion, &ast::ClosureDef::conversion)) return conversion;
  const Ex result = invoker_address(invoker, at_, at_);
  const Ex statement = node(ast::Return{at(result, at_)}, at_, at_);
  const Ex body = node(ast::Compound{b_->list(std::array{at(statement, at_)})}, at_, at_);
  const auto empty_locals = b_->seq(std::span<const ast::LocalRec>{});
  closure_locals.emplace_back();
  closures.push_back({.closure = target.scope, .call = EntityId::none, .call_type = type,
                      .body = NodeId::none, .locals = empty_locals, .invoker = EntityId::none, .conversion = conversion,
                      .invoker_body = NodeId::none, .conversion_body = body.id, .begin = at_, .body_begin = at_, .end = at_,
                      .flags = closure_flag::generated_conversion, .template_params = {}, .consts = empty_locals,
                      .const_values = {}, .captures = {}});
  return conversion;
}

auto Sema::deduce_return(const Ex* e, u32 at_) -> std::optional<QualType> {
  std::optional<QualType> t;
  QualType replaced{};
  if (!e) {
    // [dcl.type.auto.deduct]/2.2: as from a void operand, for `auto` or `decltype(auto)` alone.
    if (types().kind(declared_return_) != TypeKind::placeholder) {
      diag(at_, Diag::auto_deduction_failed, declared_return_, builtin(Builtin::void_));
      return std::nullopt;
    }
    replaced = builtin(Builtin::void_);
    t = types().add_cv(replaced, Types::cv(declared_return_));
  } else {
    Ex operand = *e;
    // Give decltype the operand's category without losing the written form of the name.
    if (implicitly_movable_local(operand)) operand.info.category = ValueCategory::xvalue;
    t = deduce_placeholder(declared_return_, operand, at_, &replaced);
  }
  // In a discarded statement, or a branch of a dependent `if constexpr`, the operand is checked
  // against what it alone deduces.
  if (no_return_deduction > 0) return !t || types().is_dependent(*t) || !return_deduced_ ? t : std::optional(return_type_);
  return_seen_ = true;
  if (!t || types().is_dependent(*t)) return t;
  if (const auto placeholder = types().placeholder_in(declared_return_);
      placeholder && types().rec(*placeholder).entity != EntityId::none &&
      !check_placeholder_constraint(*placeholder, replaced, at_)) return std::nullopt;
  if (return_deduced_ && types().canonical(*t) != types().canonical(return_type_)) {
    diag(at_, Diag::auto_inconsistent, declared_return_, *t, return_type_);
    return std::nullopt;
  }
  return_deduced_ = true;
  return_type_ = *t;
  return t;
}

auto Sema::immediate_invocation(Ex call) -> Ex {
  if (!call.ok() || immediate_context || unevaluated || !evaluate_immediate ||
      (escalated_immediate && lambdas_.empty())) return call;
  if (const auto unresolved = unresolved_default_source(call)) {
    diag(call.begin, *unresolved);
    return {NodeId::none, call.begin, call.end};
  }
  const Evaluation v = evaluate_immediate(call);
  if (!v.constant) {
    if (!v.function_instantiation_failure && escalate_immediate()) return call;
    if (v.function_instantiation_failure) {
      ++diagnosed_constant_calls;
    } else {
      const auto location = diagnostic_location(call.begin);
      if (const auto outer = as<ast::Call>(call);
          v.runtime_argument_call && outer && outer->function != EntityId::none) {
        const auto& runtime = *v.runtime_argument_call;
        const auto required = arg(w_->entities.rec(outer->function).name);
        engine::Diagnostic diagnostic{runtime.range.first, diag_id(Diag::immediate_runtime_argument),
            {arg(w_->entities.rec(runtime.function).name)}, runtime.range};
        diagnostic.notes.push_back({engine::DiagnosticRange{location, call.width()},
                                    diag_id(Diag::immediate_runtime_argument_context), {required}});
        diagnostic.notes.push_back({{}, diag_id(Diag::immediate_runtime_argument_help), {required}, true});
        emit_diagnostic(std::move(diagnostic));
        return {NodeId::none, call.begin, call.end};
      }
      engine::Diagnostic diagnostic{location, diag_id(Diag::not_constant), {arg(v.reason)}};
      if (call.end > call.begin) diagnostic.range = engine::DiagnosticRange{location, call.end - call.begin};
      if (v.failure_location && *v.failure_location != location)
        diagnostic.notes.push_back({engine::DiagnosticRange{*v.failure_location, 1},
                                    diag_id(Diag::constant_failure_location), {}});
      emit_diagnostic(std::move(diagnostic));
    }
    return {NodeId::none, call.begin, call.end};
  }
  if (!v.value) {
    // A void function: the invocation is replaced by its (empty) result, `(void)0`, so the
    // consteval function's body never runs at run time.
    QualType i = builtin(Builtin::int_);
    Ex zero = literal(i, w_->values.integer(i, 0), ValueCategory::prvalue, call.begin, call.end);
    return convert_node(zero, ast::ConversionKind::to_void, builtin(Builtin::void_));
  }
  // A manifestly constant-evaluated expression may consume an immediate pointer.
  // Its initializer checks the final value for an escape.
  if (auto entity = immediate_result_entity(*v.value)) {
    if (!constant_reference_context && !trial_initializer) {
      diag(call.begin, Diag::immediate_address, w_->entities.rec(*entity).name);
      return {NodeId::none, call.begin, call.end};
    }
    folded_immediate_result = *entity;
  }
  return literal(call.type(), *v.value, ValueCategory::prvalue, call.begin, call.end);
}

// An id-expression naming a static member function that is a dependent member of the current
// instantiation is value-dependent ([temp.dep.constexpr]/2), even when its body depends on
// nothing: each specialization has its own member, which an explicit specialization may define
// differently ([temp.expl.spec]). Its call is evaluated by the instantiation, never here (#468).
auto Sema::current_instantiation_static_call(Ex call) -> bool {
  if (!in_pattern()) return false;
  std::optional<ast::Call> direct = as<ast::Call>(call);
  // A static member called through an object sequences the discarded object first ([expr.ref]).
  if (auto sequence = as<ast::OrderedBinary>(call); sequence && sequence->op == ast::OrderedOp::comma)
    direct = as<ast::Call>({sequence->rhs.id});
  if (!direct || direct->function == EntityId::none) return false;
  const EntityId owner = w_->entities.rec(direct->function).scope;
  if (owner == EntityId::none) return false;
  const EntityKind kind = w_->entities.rec(owner).kind;
  if (kind != EntityKind::class_ && kind != EntityKind::class_template) return false;
  return types().is_dependent(types().class_type(owner));
}

// An id-expression that lookup associates with a member of the current instantiation declared
// with a dependent type is type-dependent ([temp.dep.expr]/3), and so is its call: `f(1)` for a
// member `void f(T)` is resolved by each instantiation, whose parameter types are known.
auto Sema::dependent_member_set(const Ex& callee) -> bool {
  if (!in_pattern()) return false;
  // A member template-id can depend on a generic lambda's explicit parameters even
  // when the enclosing class has already been instantiated ([temp.dep.expr]).
  const auto args = explicit_args_.find(std::to_underlying(callee.id));
  if (args != explicit_args_.end() &&
      std::ranges::any_of(args->second, [&](const TemplateArg& arg) { return dependent(arg); }))
    return true;
  const Bound& bound = bound_.at(std::to_underlying(callee.id));
  if (bound.cls == EntityId::none || !types().is_dependent(types().class_type(bound.cls))) return false;
  return std::ranges::any_of(bound.cands, [&](const MemberDeclRec* c) { return types().is_dependent(c->type); });
}

auto Sema::current_instantiation_static_callee(const Ex& callee) -> std::optional<QualType> {
  if (!in_pattern() || !callee.ok()) return std::nullopt;
  EntityId owner = EntityId::none;
  if (is_bound_member(callee)) {
    const auto bound = bound_.find(std::to_underlying(callee.id));
    if (bound == bound_.end() || bound->second.cands.empty() ||
        !std::ranges::all_of(bound->second.cands, &MemberDeclRec::is_static))
      return std::nullopt;
    owner = bound->second.cls;
  } else if (const auto ref = as<ast::DeclRef>(callee);
             ref && w_->entities.rec(ref->entity).kind == EntityKind::function) {
    owner = w_->entities.rec(ref->entity).scope;
  }
  if (owner == EntityId::none) return std::nullopt;
  const EntityKind kind = w_->entities.rec(owner).kind;
  if (kind != EntityKind::class_ && kind != EntityKind::class_template) return std::nullopt;
  const QualType cls = types().class_type(owner);
  if (!types().is_dependent(cls)) return std::nullopt;
  return types().canonical(cls);
}

auto Sema::outer_block_here() -> OuterBlock {
  OuterBlock b;
  b.function = local_scope();
  b.cls = current_class;
  std::set<u32> seen_value;
  std::set<u32> seen_type;
  for (std::size_t d = scopes_.size(); d-- > 0;) {
    const u32 ctx = context_of(d);
    for (auto p = scopes_[d].rbegin(); p != scopes_[d].rend(); ++p) {
      if (p->first == no_name() || !seen_value.insert(std::to_underlying(p->first)).second) continue;
      OuterBlock::Name n;
      n.name = p->first;
      if (p->second & capture_bit) {
        const u32 field = p->second & ~capture_bit;
        if (ctx > 0 && field < lambdas_[ctx - 1].fields.size())
          n.local = {p->first, lambdas_[ctx - 1].fields[field].type, EntityId::none, NodeId::none, 0};
        b.names.push_back(std::move(n));
        continue;
      }
      n.local = ctx == lambdas_.size() ? locals_[p->second] : lambdas_[ctx].outer_locals[p->second];
      n.local.decl = NodeId::none;
      if (auto tracked = unused_locals_.find({ctx, p->second}); tracked != unused_locals_.end())
        n.unused_local = diagnostic_location(tracked->second);
      const auto& values = ctx == lambdas_.size() ? local_values_ : lambdas_[ctx].outer_values;
      if (p->second < values.size()) n.value = values[p->second];
      const auto& referents = ctx == lambdas_.size() ? local_referents_ : lambdas_[ctx].outer_referents;
      if (auto referent = referents.find(p->second); referent != referents.end()) n.referent = referent->second;
      b.names.push_back(std::move(n));
    }
    for (auto t = block_types_.rbegin(); t != block_types_.rend(); ++t)
      if (t->depth == d && !t->is_tag && seen_type.insert(std::to_underlying(t->name)).second) {
        seen_value.insert(std::to_underlying(t->name));
        b.names.push_back({OuterBlock::Name::Kind::type, t->name, {}, std::nullopt, t->type, {}, EntityId::none, true, false, false});
      }
    std::map<u32, std::size_t> depth_usings;
    for (const BlockUsing& u : block_usings_) {
      if (u.depth != d) continue;
      const u32 key = std::to_underlying(u.name);
      const bool has_value = std::ranges::any_of(u.decls, [](const ast::DeclSema& decl) { return !is_type(decl.kind); });
      if (auto it = depth_usings.find(key); it != depth_usings.end()) {
        OuterBlock::Name& existing = b.names[it->second];
        existing.decls.insert(existing.decls.end(), u.decls.begin(), u.decls.end());
        if (u.type_index && !existing.type) {
          const ast::DeclSema& decl = u.decls[*u.type_index];
          existing.type = decl.type;
          existing.type_alias = decl.kind == ast::DeclKind::type_alias;
          existing.type_template = (decl.flags & decl_flag::template_) != 0;
        }
        continue;
      }
      const bool keep_type = u.type_index && !seen_type.contains(key);
      const bool keep_value = (has_value || keep_type) && !seen_value.contains(key);
      if (!keep_type && !keep_value) continue;
      OuterBlock::Name n;
      n.kind = OuterBlock::Name::Kind::using_;
      n.name = u.name;
      n.decls = u.decls;
      if (u.type_index) {
        const ast::DeclSema& decl = u.decls[*u.type_index];
        n.type = decl.type;
        n.type_alias = decl.kind == ast::DeclKind::type_alias;
        n.type_template = (decl.flags & decl_flag::template_) != 0;
      }
      depth_usings.emplace(key, b.names.size());
      b.names.push_back(std::move(n));
    }
    for (const auto& [key, idx] : depth_usings) {
      if (b.names[idx].type) seen_type.insert(key);
      seen_value.insert(key);
    }
    for (auto u = using_enums_.rbegin(); u != using_enums_.rend(); ++u) {
      if (u->first != d) continue;
      b.using_enums.push_back(u->second);
      if (const EnumRec* er = enum_rec(u->second))
        for (const EnumeratorRec& en : er->enumerators)
          if (seen_value.insert(std::to_underlying(en.name)).second)
            b.names.push_back({OuterBlock::Name::Kind::enumerator, en.name, {}, std::nullopt, std::nullopt, {}, u->second});
    }
    for (auto t = block_types_.rbegin(); t != block_types_.rend(); ++t)
      if (t->depth == d && t->is_tag && seen_type.insert(std::to_underlying(t->name)).second) {
        seen_value.insert(std::to_underlying(t->name));
        b.names.push_back({OuterBlock::Name::Kind::type, t->name, {}, std::nullopt, t->type, {}, EntityId::none, false, false, true});
      }
    for (const BlockAlias& a : block_aliases_)
      if (a.depth == d && seen_value.insert(std::to_underlying(a.name)).second)
        b.names.push_back({OuterBlock::Name::Kind::namespace_alias, a.name, {}, std::nullopt, std::nullopt, {}, a.ns});
    for (const auto& [depth, ns] : block_directives_)
      if (depth == d) b.directives.push_back(ns);
  }
  b.template_scopes = template_scopes;
  b.template_args = template_args;
  b.templated = in_pattern();
  b.outer = outer() ? outer_block : nullptr;
  return b;
}

auto Sema::outer_block_expr(const OuterBlock& b, NameId name, u32 begin, u32 end, bool callee) -> std::optional<Ex> {
  for (const OuterBlock::Name& n : b.names) {
    if (n.name != name) continue;
    switch (n.kind) {
    case OuterBlock::Name::Kind::type:
      diag(begin, Diag::type_as_expression, name);
      return Ex{NodeId::none, begin, end};
    case OuterBlock::Name::Kind::namespace_alias:
      diag(begin, Diag::expected_expression);
      return Ex{NodeId::none, begin, end};
    case OuterBlock::Name::Kind::using_:
      return decls_expr(std::vector<ast::DeclSema>(n.decls), true, name, begin, end, callee,
                        ExprLookup::unqualified_namespace);
    case OuterBlock::Name::Kind::enumerator:
      if (auto r = find_enumerator(n.ns, name, begin, end)) return *r;
      continue;
    case OuterBlock::Name::Kind::local: break;
    }
    if (n.unused_local) q_->use_outer_local(*n.unused_local);
    const ast::LocalRec& l = n.local;
    if (l.flags & local_flag::ambiguous_binding) {
      diag(begin, Diag::ambiguous_name, name);
      return Ex{NodeId::none, begin, end};
    }
    if (l.entity != EntityId::none) {  // a static or thread_local local ([basic.stc])
      ExprInfo info{types().referee(l.type), ValueCategory::lvalue, 0};
      return node(ast::DeclRef{info, l.entity}, begin, end, info);
    }
    if (unevaluated > 0) {
      QualType declared = local_declared_type(l);
      ExprInfo info{types().referee(declared), ValueCategory::lvalue, 0};
      Ex e = node(ast::Dependent{info, b_->list(std::vector<Child>{})}, begin, end, info);
      declared_types_[std::to_underlying(e.id)] = declared;
      return e;
    }
    return inaccessible_local(l, n.value, n.referent, true, begin, end);
  }
  for (EntityId e : b.using_enums)
    if (auto r = find_enumerator(e, name, begin, end)) return *r;
  return std::nullopt;
}

auto Sema::accessible(EntityId c, ast::Access a, EntityId naming) -> bool {
  if (a == ast::Access::public_ || a == ast::Access::none) return true;
  if (a == ast::Access::protected_ && naming != EntityId::none && naming != c && accessible(naming, ast::Access::private_))
    return true;
  const ClassRec* cr = class_rec(c);
  if (!cr) return true;
  auto befriended = [&](EntityId e) { return cr->befriends(e, w_->entities); };
  if (current_function != EntityId::none && befriended(current_function)) return true;
  for (EntityId k = current_class; k != EntityId::none; k = w_->entities.rec(k).scope) {
    const EntityRec& r = w_->entities.rec(k);
    // A local class has the access of the function it is in ([class.local]/1).
    if (r.kind == EntityKind::function || r.kind == EntityKind::function_template || r.kind == EntityKind::constructor ||
        r.kind == EntityKind::destructor) {
      if (befriended(k)) return true;
      continue;
    }
    if (r.kind != EntityKind::class_ && r.kind != EntityKind::class_template) break;
    if (k == c || befriended(k)) return true;
    int paths = 0;
    if (a == ast::Access::protected_) {
      if (base_path(k, c, paths)) return true;
      auto bases = k == current_class && !completing_bases.empty() ? completing_bases : q_->instantiating_base_records(k);
      if (bases.empty()) bases = class_prefix_bases(k);
      if (bases.empty() && (k == current_class || encloses_current_class(k))) bases = q_->defining_base_records(k);
      for (const BaseRec& base : bases)
        if (base.cls == c || base_path(base.cls, c, paths)) return true;
    }
  }
  return false;
}

auto Sema::direct_member(EntityId c, const ClassRec& cr, NameId name) -> std::optional<Found> {
  for (u32 i = 0; i < cr.fields.size(); ++i)
    if (cr.fields[i].name == name) return Found{&cr.fields[i], i, nullptr, c};
  // The members of an anonymous union are found as the enclosing class's ([class.union.anon]/1).
  for (u32 i = 0; i < cr.fields.size(); ++i) {
    if (!anonymous_union_field(cr.fields[i])) continue;
    const EntityId u = types().class_of(cr.fields[i].type);
    auto inner = direct_member(u, *class_rec(u), name);
    if (!inner || !inner->field) continue;
    Found r{inner->field, inner->index, nullptr, c};
    r.anonymous.push_back({&cr.fields[i], i});
    for (const Found::Hop& hop : inner->anonymous) r.anonymous.push_back(hop);
    return r;
  }
  for (const MemberDeclRec& m : cr.members) {
    if (m.name != name || m.is_ctor || m.is_dtor) continue;
    // The synthetic invoker remains available to the checked lambda conversion.
    if (cr.closure && m.is_static && m.is_function && ins().names.spelling(name) == "__invoke" &&
        classes().layout_requires_virtual_support(types().rec(m.type).inner)) continue;
    return Found{nullptr, 0, &m, c};
  }
  // A base member a using-declaration of `c` introduced is found as a member of `c` ([namespace.udecl]/1).
  for (const MemberDeclRec& m : cr.introduced)
    if (m.name == name) return Found{nullptr, 0, &m, c};
  // So is a data member or enumerator, reached through the base that declares it (#1425).
  for (const ClassRec::UsingMember& u : cr.using_members)
    if (u.name == name)
      if (auto found = find_member(u.base, name); found && !found->ambiguous) {
        found->via = c;
        return found;
      }
  for (const NestedType& nested : cr.types) {
    // A type alias does not introduce the enumerators of the enumeration it names.
    if (!types().is_enum(nested.type) || types().enum_of(nested.type) != nested.entity) continue;
    const EnumRec* e = enum_rec(nested.entity);
    if (!e || e->scoped) continue;
    for (const EnumeratorRec& value : e->enumerators)
      if (value.name == name) return Found{.owner = c, .nested_type = nested.entity, .enumerator = value.entity};
  }
  for (EntityId enumeration : cr.using_enums)
    if (const EnumRec* e = enum_rec(enumeration))
      for (const EnumeratorRec& value : e->enumerators)
        if (value.name == name) return Found{.owner = c, .nested_type = enumeration, .enumerator = value.entity};
  for (const NestedType& nested : cr.types)
    if (nested.name == name) return Found{.owner = c, .nested_type = nested.entity};
  for (const NestedType& alias : cr.alias_templates)
    if (alias.name == name) return Found{.owner = c, .nested_type = alias.entity};
  return std::nullopt;
}

auto Sema::anonymous_member_object(Ex object, bool arrow, const Found& found, u32 begin) -> Ex {
  for (const Found::Hop& hop : found.anonymous) {
    if (!object.ok()) return object;
    const QualType ct = arrow ? types().pointee(object.type()) : object.type();
    const QualType t = field_access_type(*hop.field, ct);
    const ValueCategory cat = arrow || object.cat() == ValueCategory::lvalue ? ValueCategory::lvalue : ValueCategory::xvalue;
    ExprInfo info{t, cat, 0};
    object = node(ast::Member{info, hop.field->entity, hop.index, arrow ? 1u : 0u, 0u, at(object, begin)}, begin, object.end, info);
    arrow = false;
  }
  return object;
}

auto Sema::qualified_class_prefix_value(EntityId cls, NameId name, u32 begin, u32 end) -> std::optional<Ex> {
  bool in_class = cls == current_class;
  for (const OwnDecl& d : own) {
    if (d.sema.kind != ast::DeclKind::enum_ || d.sema.entity == EntityId::none ||
        w_->entities.rec(d.sema.entity).scope != cls) continue;
    if (const EnumRec* e = q_->defining_enum(d.sema.entity)) {
      in_class = true;
      if (!e->scoped)
        if (auto value = find_enumerator(d.sema.entity, name, begin, end)) return value;
    }
  }
  if (!in_class) return std::nullopt;
  const auto static_data = [&](const ast::DeclSema& d) {
    return d.kind == ast::DeclKind::variable && (d.flags & decl_flag::static_) &&
           d.entity != EntityId::none && w_->entities.rec(d.entity).scope == cls;
  };
  for (const OwnDecl& d : own)
    if (d.name == name && static_data(d.sema)) return static_member(cls, d.sema.entity, d.sema.type, begin, end);
  std::vector<ast::DeclSema> functions;
  if (auto declaration = q_->earlier_member(name, /*type_only=*/false, &functions)) {
    if (static_data(*declaration)) return static_member(cls, declaration->entity, declaration->type, begin, end);
    if (declaration->kind == ast::DeclKind::function) {
      const auto is_static = [](const ast::DeclSema& d) { return (d.flags & decl_flag::static_) != 0 && !d.explicit_object; };
      if (!functions.empty() && std::ranges::all_of(functions, is_static))
        return decls_expr(std::move(functions), true, name, begin, end, true);
      if (is_static(*declaration)) return decls_expr({*declaration}, true, name, begin, end, true);
    }
    if (declaration->kind == ast::DeclKind::enumerator && declaration->entity != EntityId::none) {
      const EntityId enumeration = w_->entities.rec(declaration->entity).scope;
      if (w_->entities.rec(enumeration).scope == cls)
        return enumerator(declaration->entity, declaration->type, begin, end);
    }
  }
  return std::nullopt;
}

auto Sema::member_call_defaults(const MemberDeclRec& member, std::size_t supplied) -> std::vector<NodeId> {
  const auto& parameters = types().rec(member.type).params;
  if (!member.is_template && !member.is_ctor && supplied < parameters.size() &&
      (supplied >= member.defaults.size() || member.defaults[supplied] == NodeId::none)) {
    if (const auto definition = q_->visible_member_definition(member.entity)) return defaults_of(*definition);
  }
  return member.defaults;
}

bool Sema::overload_constraints_satisfied(Templates& t, const ast::DeclSema& pattern,
                                          std::span<const TemplateArg> args, CandidateRejections& evidence) {
  if (pattern.constraints == ConstId::none) return true;
  const auto parameters = ins().seqs.elements(pattern.template_params);
  const auto constraint =
      t.substitute_for_satisfaction(pattern.constraints, Bindings::of(parameters.empty() ? 0 : parameters[0].depth, args));
  if (constraint && q_->satisfied(*constraint).value_or(true)) return true;
  rejected(&evidence, pattern.entity, Diag::candidate_constraints, constraint.value_or(ConstId::none),
           w_->entities.rec(pattern.entity).name);
  return false;
}

auto Sema::explicit_object_call(Ex callee, std::vector<Ex> args, u32 end, u32 paren_at) -> Ex {
  const u32 begin = callee.begin;
  Ex fail{NodeId::none, begin, end};
  auto m = *as<ast::Member>(callee);
  const Bound& bound = bound_.at(std::to_underlying(callee.id));
  const NameId name = bound.cands.front()->name;
  // A set that mixes them with implicit object or static member functions is not done yet
  // (#1791): their object arguments are compared otherwise ([over.match.funcs.general]/4–5).
  if (!std::ranges::all_of(bound.cands, &MemberDeclRec::explicit_object)) {
    diag(paren_at, Diag::not_supported, lex::Tk::kw_this);
    return fail;
  }
  if (!bound.object) {  // [expr.prim.id.general]/4: `f()` names no object outside a member function
    diag(begin, Diag::member_without_object, name);
    return fail;
  }
  // The object expression, `*p` for `p->f` ([expr.ref]/2), is the first argument.
  Ex object = *bound.object;
  if (m.arrow) {
    ExprInfo oi{types().pointee(object.type()), ValueCategory::lvalue, 0};
    object = node(ast::Unary{oi, ast::UnaryOp::deref, at(object, object.begin)}, object.begin, object.end, oi);
  }
  std::vector<Ex> all;
  all.reserve(args.size() + 1);
  all.push_back(object);
  all.append_range(args);
  auto ex = explicit_args_.find(std::to_underlying(callee.id));
  std::span<const TemplateArg> explicit_args;
  if (ex != explicit_args_.end()) explicit_args = ex->second;
  std::vector<ArgShape> shapes;
  for (const Ex& a : all) shapes.push_back(argument_shape(a));
  // A braced-init-list argument copy-list-initializes its parameter ([expr.call]/7); the object
  // argument is never one.
  std::vector<const Braced*> lists;
  if (std::ranges::any_of(args, [&](const Ex& a) { return is_braced(a); }))
    for (const Ex& a : all) lists.push_back(braced_list(a));
  std::vector<Candidate> cands;
  std::vector<const MemberDeclRec*> recs;
  std::deque<ast::DeclSema> patterns;
  CandidateRejections evidence;
  evidence.explicit_object = true;
  for (const MemberDeclRec* c : bound.cands) {
    if (!c->is_template) {
      if (ex != explicit_args_.end() || c->ineligible) continue;
      if (!trailing_constraints_satisfied(c->constraints)) {
        rejected(&evidence, c->entity, Diag::candidate_constraints, c->constraints, c->name);
        continue;
      }
      cands.push_back({c->entity, c->type, true, c->is_deleted, nullptr, member_call_defaults(*c, all.size())});
      cands.back().constraints = c->constraints;
      recs.push_back(c);
      continue;
    }
    // [temp.deduct.call]: the explicit object parameter deduces from the object expression as
    // any parameter from its argument.
    auto tmpl = q_->template_decl(c->entity);
    if (!tmpl) continue;
    const ast::DeclSema& td = patterns.emplace_back(*tmpl);
    Templates t = templates_for_use(callee.begin);
    CallDeductionFailure deduction;
    auto targs = t.deduce_call(td, shapes, explicit_args, c->defaults, &deduction);
    if (!targs) {
      record_deduction_rejection(evidence, c->entity, std::nullopt, c->name, deduction, shapes);
      continue;
    }
    auto constraints = templates();
    if (!overload_constraints_satisfied(constraints, td, *targs, evidence)) continue;
    auto st = t.specialization_type(td, *targs);
    if (!st) {
      rejected(&evidence, c->entity, Diag::candidate_substitution, ConstId::none, c->name);
      continue;
    }
    cands.push_back({specialization(td, *targs, *st), *st, true, c->is_deleted, &td, c->defaults});
    recs.push_back(c);
  }
  auto chosen = resolve(cands, all, begin, name, std::nullopt, std::nullopt, lists, false, false,
                        std::nullopt, &evidence, end);
  if (!chosen) return fail;
  const MemberDeclRec* d = recs[*chosen];
  const Candidate& k = cands[*chosen];
  if (!check_access(bound.cls, d->entity, d->name, bound.name_at, bound.naming)) return fail;
  EntityId fe = k.entity;
  auto type = k.pattern ? q_->replay_member_exception(*this, *k.pattern, k.entity, k.type) : std::optional(k.type);
  if (!type) return fail;
  if (k.pattern) {
    if (*type != k.type) fe = specialization(*k.pattern, w_->entities.rec(k.entity).args, *type);
    if (!unevaluated || types().has_placeholder(types().rec(*type).inner))
      demands.push_back({fe, ast::Loc{item_, loc_base_ + begin}, std::nullopt,
                         end > begin ? std::optional(engine::DiagnosticRange{diagnostic_location(begin), end - begin}) : std::nullopt});
  }
  auto dt = deduced_function(fe, *type, begin, end);
  if (!dt) return fail;
  TypeRec fr = types().rec(*dt);
  const u32 invocation_at = bound.explicit_receiver ? bound.name_at : begin;
  auto children = call_args(fr, all, begin, paren_at, invocation_at, k.defaults, DefaultArgumentOrigin::interned, fe);
  if (!children) return fail;
  ExprInfo info = result_info(fr.inner);
  // The callee names the function; its object is evaluated as the first argument.
  return node(ast::Call{info, fe, at(callee, begin), b_->list(*children)}, begin, end, info);
}

auto Sema::member_call(Ex callee, std::vector<Ex> args, u32 end, u32 paren_at, bool assignment_notation,
                       bool implicit_allocation_size) -> Ex {
  if (std::ranges::any_of(bound_.at(std::to_underlying(callee.id)).cands, &MemberDeclRec::explicit_object))
    return explicit_object_call(std::move(callee), std::move(args), end, paren_at);
  u32 begin = callee.begin;
  Ex fail{NodeId::none, begin, end};
  auto m = *as<ast::Member>(callee);
  const Bound& bound = bound_.at(std::to_underlying(callee.id));
  // An enum-prefix binding has no receiver. Only its selected static candidate can be called.
  const bool objectless_prefix = !bound.prefix_candidates.empty() && !bound.object;
  // A braced-init-list argument copy-list-initializes its parameter ([expr.call]/7), ranked by
  // [over.ics.list].
  std::vector<const Braced*> lists;
  if (std::ranges::any_of(args, [&](const Ex& a) { return is_braced(a); }))
    for (const Ex& a : args) lists.push_back(braced_list(a));
  if (!objectless_prefix && std::ranges::any_of(bound.cands, [&](const MemberDeclRec* candidate) {
        return candidate->is_virtual && types().rec(candidate->type).fn_ref != ast::RefQual::none;
      })) {
    diag(paren_at, Diag::virtual_ref_call);
    return fail;
  }
  std::optional<Ex> object = bound.object;
  // The object's cv-qualifiers, which a non-static member function must have ([class.this]).
  std::optional<Cv> object_cv;
  if (object) object_cv = Types::cv(m.arrow ? types().pointee(object->type()) : object->type());
  // The candidates: each member function, and of each member function template the
  // specialization deduction gives ([temp.over]/1, [temp.mem]); explicit template arguments name
  // only templates ([temp.arg.explicit]).
  auto ex = explicit_args_.find(std::to_underlying(callee.id));
  std::span<const TemplateArg> explicit_args;
  if (ex != explicit_args_.end()) explicit_args = ex->second;
  std::vector<ArgShape> shapes;
  for (const Ex& a : args) shapes.push_back(argument_shape(a));
  std::vector<Candidate> cands;
  std::vector<const MemberDeclRec*> recs;
  std::deque<ast::DeclSema> patterns;
  CandidateRejections evidence;
  evidence.implicit_allocation_size = implicit_allocation_size;
  std::vector<std::vector<TemplateArg>> deduced;  // a generic lambda operator's arguments, by candidate
  const bool lvalue_assignment = object && (m.arrow || object->cat() == ValueCategory::lvalue) &&
                                 ins().names.spelling(bound.cands.front()->name) == "operator=";
  for (const MemberDeclRec* c : bound.cands) {
    if (lvalue_assignment && types().rec(c->type).fn_ref == ast::RefQual::rvalue) continue;
    if (!c->head.empty()) {
      // A generic lambda's function call operator, a template whose definition is its lambda's:
      // the specialization deduction gives ([temp.over]/1), instantiated by `generic_call`.
      ast::DeclSema& td = patterns.emplace_back();
      td.entity = c->entity;
      td.type = c->type;
      td.kind = ast::DeclKind::function;
      td.constraints = w_->entities.rec(c->entity).lambda_constraints;
      td.template_params = ins().intern_seq(std::span<const ast::TemplateParamSema>(c->head));
      Templates t = templates_for_use(callee.begin);
      CallDeductionFailure deduction;
      auto targs = t.deduce_call(td, shapes, explicit_args, {}, &deduction);
      if (!targs) {
        // This path does not retain lambda parameter defaults (#300).
        if (deduction.kind == CallDeductionFailure::Kind::too_few) deduction = {};
        record_deduction_rejection(evidence, c->entity, std::nullopt, c->name, deduction, shapes);
        continue;
      }
      if (!overload_constraints_satisfied(t, td, *targs, evidence)) continue;
      auto st = t.specialization_type(td, *targs);
      if (!st) {
        rejected(&evidence, c->entity, Diag::candidate_substitution, ConstId::none, c->name);
        continue;
      }
      // Its specialization is a function template specialization, ranked after a non-template
      // and ordered with other templates ([over.match.best.general]/2.4-2.6), also when a
      // using-declaration brings it in beside other `operator()`s ([namespace.udecl]).
      cands.push_back({c->entity, *st, c->is_static, c->is_deleted, &td});
      recs.push_back(c);
      deduced.push_back(std::move(*targs));
      continue;
    }
    if (!c->is_template) {
      if (ex != explicit_args_.end() || c->ineligible) continue;
      if (!trailing_constraints_satisfied(c->constraints)) {
        rejected(&evidence, c->entity, Diag::candidate_constraints, c->constraints, c->name);
        continue;
      }
      // [over.match.funcs.general]/8: a defaulted move assignment operator defined as deleted is
      // no candidate.
      if (c->explicit_defaulted_assignment && types().rec(types().rec(c->type).params.front()).rvalue_ref &&
          (c->copy_assignment == CopyAssignment::deleted || c->copy_assignment == CopyAssignment::const_member)) continue;
      cands.push_back({c->entity, c->type, c->is_static, c->is_deleted, nullptr, member_call_defaults(*c, args.size())});
      cands.back().constraints = c->constraints;
      recs.push_back(c);
      deduced.emplace_back();
      continue;
    }
    auto tmpl = q_->template_decl(c->entity);
    if (!tmpl) continue;
    const ast::DeclSema& td = patterns.emplace_back(*tmpl);
    Templates t = templates_for_use(callee.begin);
    CallDeductionFailure deduction;
    auto targs = t.deduce_call(td, shapes, explicit_args, c->defaults, &deduction);
    if (!targs) {
      record_deduction_rejection(evidence, c->entity, std::nullopt, c->name, deduction, shapes);
      continue;
    }
    if (!overload_constraints_satisfied(t, td, *targs, evidence)) continue;
    auto st = t.specialization_type(td, *targs);
    if (!st) {
      rejected(&evidence, c->entity, Diag::candidate_substitution, ConstId::none, c->name);
      continue;
    }
    cands.push_back({specialization(td, *targs, *st), *st, c->is_static, c->is_deleted, &td, c->defaults});
    recs.push_back(c);
    deduced.emplace_back();
  }
  NameId name = bound.cands.front()->name;
  // [class.this]: a non-static member function needs the object's cv-qualifiers.
  if (object_cv && !cands.empty() && std::ranges::none_of(cands, [&](const Candidate& c) {
        return c.no_object || cv_within(*object_cv, types().rec(c.type).fn_cv);
      })) {
    diag(begin, Diag::const_member_call, name);
    return fail;
  }
  // A sole trivial implicit copy can bind to a temporary made by a converting constructor.
  // Prepare that conversion before ranking the reference binding. With competing assignment
  // candidates, their user-defined conversions need to be ranked together.
  if (assignment_notation && lvalue_assignment && args.size() == 1 && recs.size() == 1 &&
      recs.front()->copy_assignment == CopyAssignment::trivial) {
    const QualType parameter = types().rec(cands.front().type).params.front();
    const QualType target = types().referee(parameter);
    Ex& source = args.front();
    if (object_cv == Cv::none && !same_unqualified(source.type(), target) && !ics(source, parameter).viable) {
      const ClassRec* cls = class_rec(bound.cls);
      if (cls && cls->user_ctors && this->object_cv(target) == Cv::const_) {
        source = convert(source, Types::unqualified(target), source.begin);
        if (!source.ok()) return fail;
      }
    }
  }
  const bool object_rvalue = object && !m.arrow && object->cat() != ValueCategory::lvalue;
  auto chosen = resolve(cands, args, begin, name, object_cv, std::nullopt, lists, object_rvalue,
                        false, std::nullopt, &evidence, end);
  if (!chosen) return fail;
  const MemberDeclRec* d = recs[*chosen];
  // A base member a using-declaration introduced: overload resolution took the implicit object
  // parameter as the naming class's ([over.match.funcs.general]/4); the call's object is the
  // base subobject that declares it, `object_cls`.
  const bool introduced = introduced_member(bound.cls, d);
  const EntityId object_cls = introduced ? w_->entities.rec(d->entity).scope : bound.cls;
  const Candidate& k = cands[*chosen];
  if (!check_access(bound.cls, d->entity, d->name, bound.name_at, bound.naming)) return fail;
  if (objectless_prefix && !d->is_static) {
    diag(begin, Diag::member_without_object, d->name);
    return fail;
  }
  std::optional<u32> virtual_slot;
  const ClassRec* dynamic_owner = d->is_virtual ? class_rec(w_->entities.rec(d->entity).scope) : nullptr;
  if (dynamic_owner && !dynamic_owner->dynamic) dynamic_owner = nullptr;
  const bool immediate_virtual = d->is_virtual && d->is_consteval;
  // A pattern's own member: its specializations have the tables ([temp.dep.type]).
  const bool pattern_member = d->is_virtual && types().is_dependent(types().class_type(w_->entities.rec(d->entity).scope));
  if (unevaluated == 0 && !pattern_member) {
    if (immediate_virtual) {
      if (!dynamic_owner || !object || assignment_notation) {
        diag(paren_at, Diag::virtual_immediate_call);
        return fail;
      }
    } else if (dynamic_owner) {
      // Itanium C++ ABI §3.2.4: dispatch through the slot the declaration occupies in its own
      // class's table. A qualified name calls the named function directly ([class.virtual]/16).
      if (!object || assignment_notation) {
        diag(paren_at, Diag::virtual_call);
        return fail;
      }
      if (!bound.qualified) {
        virtual_slot = dynamic_owner->dynamic->slot_of(d->entity);
        if (!virtual_slot) {
          diag(paren_at, Diag::virtual_call);
          return fail;
        }
      }
    } else if (d->is_virtual) {
      const auto* record = virtual_consumer(object_cls);
      // The pure interface has a known call shape independently of its object layout.
      if (!record && d->is_pure && bound.explicit_receiver && !bound.qualified && bound.naming == bound.cls &&
          q_->peer_pure_dispatch(object_cls)) record = class_rec(object_cls);
      if (!record || !object || assignment_notation ||
          (!m.arrow && (object->cat() != ValueCategory::lvalue ||
                        (record->peer_virtual_layout == PeerVirtualLayout::primary_base && !peer_object_lvalue(*object))))) {
        diag(paren_at, Diag::virtual_call);
        return fail;
      }
      if (!bound.qualified) {
        const bool derived = record->peer_virtual_layout == PeerVirtualLayout::primary_base;
        const ClassRec* root = derived ? class_rec(record->bases.front().cls) : record;
        if (root) virtual_slot = native_virtual_root_slot(*root, derived ? d->overridden_virtual : d->entity);
        if (!virtual_slot) {
          diag(paren_at, Diag::virtual_call);
          return fail;
        }
      }
    } else if (!d->is_static && !require_supported_virtual_layout(types().class_type(object_cls), paren_at)) {
      return fail;
    }
  }
  const auto copy_assignment = d->copy_assignment;
  const bool representation_copy = copy_assignment == CopyAssignment::trivial && !d->trivial_call;
  if (copy_assignment != CopyAssignment::none) {
    QualType ct = types().class_type(object_cls);
    if (!usable_copy_assignment(copy_assignment, ct, paren_at)) return fail;
    if ((!representation_copy || !assignment_notation) &&
        !usable_copy_assignment(q_->require_copy_assignment(d->entity), ct, paren_at)) return fail;
  }
  EntityId fe = k.entity;
  std::optional<QualType> dt;
  const auto call_site = (k.pattern || !d->head.empty()) && end > begin
      ? std::optional(engine::DiagnosticRange{diagnostic_location(begin), end - begin}) : std::nullopt;
  if (!d->head.empty()) {
    auto g = generic_call(*d, deduced[*chosen], begin, /*demand_definition=*/true, call_site);
    if (!g) return fail;
    fe = g->spec;
    dt = g->type;
  } else {
    auto type = k.pattern ? q_->replay_member_exception(*this, *k.pattern, k.entity, k.type) : std::optional(k.type);
    if (!type) return fail;
    if (k.pattern) {
      if (*type != k.type) fe = specialization(*k.pattern, w_->entities.rec(k.entity).args, *type);
      // An unevaluated call needs the exception specification and return type ([temp.inst]).
      if (!unevaluated || types().has_placeholder(types().rec(*type).inner))
        demands.push_back({fe, ast::Loc{item_, loc_base_ + begin}, std::nullopt, call_site});
    }
    dt = deduced_function(fe, *type, begin, end);
  }
  if (!dt) return fail;
  TypeRec fr = types().rec(*dt);
  if (unevaluated == 0 && d->head.empty() && closure_member(*w_, fe) &&
      !require_supported_virtual_layout(fr.inner, paren_at))
    return fail;
  const u32 invocation_at = bound.explicit_receiver ? bound.name_at : begin;
  auto children = call_args(fr, args, begin, paren_at, invocation_at, cands[*chosen].defaults,
                            DefaultArgumentOrigin::interned, fe);
  if (!children) return fail;
  ExprInfo info = result_info(fr.inner);
  if (pending_enclosing_read_calls_.contains(fe)) info.flags |= expr_flag::dependent;
  if (d->is_static) {
    // The object expression is evaluated, then discarded ([expr.ref]).
    Ex call = node(ast::Call{info, fe, at(callee, begin), b_->list(*children)}, begin, end, info);
    // Lookup can supply a `this` pointer to rank a mixed unqualified or qualified overload
    // set. Selecting a static member evaluates a receiver only when the call has one.
    if (!object || (m.arrow && !bound.explicit_receiver))
      return call;
    // A prvalue object is materialized ([expr.ref]/2, [class.temporary]/2), as `S{}[i]` for a
    // static `operator[]` has it.
    const bool materialized = !object->glvalue() && types().is_class(object->type());
    Ex receiver = materialized || (types().is_class(fr.inner) && ordinary_immediate_member(fe, fr.inner))
                      ? discarded(*object) : *object;
    if (!receiver.ok()) return fail;
    Ex effects = convert_node(receiver, ast::ConversionKind::to_void, builtin(Builtin::void_));
    return node(ast::OrderedBinary{info, ast::OrderedOp::comma, at(effects, begin), at(call, begin)}, begin, end, info);
  }
  if (!object) {
    diag(begin, Diag::member_without_object, d->name);
    return fail;
  }
  Ex o = *object;
  // The using-declaration's access governs ([namespace.udecl]/16), not the base's.
  if (introduced) {
    if (!m.arrow && !o.glvalue()) o = materialize(o, o.type(), false);
    o = to_base(o, object_cls, paren_at, false, /*check_access=*/false);
    if (!o.ok()) return fail;
  }
  // Itanium C++ ABI §3.2.4: a virtual call dispatches through its declaring class's table, at
  // that base subobject's vptr (#1154).
  if (virtual_slot && dynamic_owner && w_->entities.rec(d->entity).scope != object_cls) {
    if (!m.arrow && !o.glvalue()) o = materialize(o, o.type(), false);
    o = to_base(o, w_->entities.rec(d->entity).scope, paren_at, false, /*check_access=*/false);
    if (!o.ok()) return fail;
  }
  if (assignment_notation && representation_copy) {
    // The chosen reference argument already designates the source object. Assignment does not
    // initialize a new class value, even when the copy constructor is deleted.
    return node(ast::Assign{info, ast::AssignOp::trivial_class_copy, at(o, begin), children->front(), info.type},
                begin, end, info);
  }
  if (!m.arrow) {
    // A prvalue object is materialized: the call's object is a temporary ([class.temporary]/2).
    if (!o.glvalue()) o = materialize(o, o.type(), false);
    ExprInfo pi{types().pointer(o.type()), ValueCategory::prvalue, 0};
    o = node(ast::Unary{pi, ast::UnaryOp::address_of, at(o, o.begin)}, o.begin, o.end, pi);
  }
  if (assignment_notation) {
    contract_assert(children->size() == 1);
    return node(ast::AssignmentCall{info, fe, children->front(), at(o, begin)}, begin, end, info);
  }
  if (immediate_virtual) {
    if (!unevaluated &&
        (fr.variadic || info.category != ValueCategory::prvalue || !supported_immediate_member_result(info.type))) {
      diag(paren_at, Diag::virtual_immediate_call);
      return fail;
    }
    return immediate_invocation(node(ast::ImmediateVirtualCall{info, fe, at(o, begin), b_->list(*children), u8(bound.qualified)},
                                     begin, end, info));
  }
  if (virtual_slot) {
    // A virtual function that is not pure is odr-used ([basic.def.odr]): a specialization's is instantiated.
    if (!d->is_pure && w_->entities.rec(w_->entities.rec(d->entity).scope).templ != EntityId::none)
      demands.push_back({d->entity, ast::Loc{item_, loc_base_ + begin}});
    // BOOTSTRAP: -Warray-bounds: reserved and appended. At -O3 GCC 16.2 reports libycxx's
    // in-place insert after a one-element vector as writing past its allocation (#748).
    // Without the bug: `std::vector<QualType> parameters{o.type()};` and
    // `parameters.insert(parameters.end(), fr.params.begin(), fr.params.end());`
    std::vector<QualType> parameters;
    parameters.reserve(1 + fr.params.size());
    parameters.push_back(o.type());
    parameters.append_range(fr.params);
    // The pure dispatch profile certifies a nonthrowing prototype for initializer selection.
    const auto pointer = types().pointer(types().function(fr.inner, parameters, false, LangLinkage::cxx,
                                                          Cv::none, ast::RefQual::none,
                                                          (d->is_pure || dynamic_owner) && fr.fn_noexcept));
    const auto selection = ins().intern_seq<ast::VirtualMemberSelection>({{*virtual_slot, dynamic_owner ? fe : EntityId::none}});
    return node(ast::VirtualMemberCall{info, pointer, selection, at(o, begin), b_->list(*children)}, begin, end, info);
  }
  return node(ast::MemberCall{info, fe, at(o, begin), b_->list(*children)}, begin, end, info);
}

// [over.best.ics]/6, [over.match.copy]/1.1: whether a converting constructor of class `to`
// copy-initializes it from `a`, where `constructor_ics` cannot tell without deduction: a class
// template specialization, or a class with constructor templates (`view<C>(const C*)` for a
// string literal). A trial copy-initialization by the constructors decides
// (`trial_initialization`); a failure it cannot classify leaves the candidate not viable (#2129).
// The demands the trial made are discarded: the call it stands for is not made.
auto Sema::converting_constructor_ics(const Ex& a, QualType to) -> Ics {
  if (dependent(a) || types().is_dependent(to)) return {};
  const auto demanded = demands.size();
  const bool viable =
      trial_initialization([&] { return construct(to, {a}, a.begin, a.end, Construction::copy); }) == PointerConversion::yes;
  demands.erase(demands.begin() + static_cast<std::ptrdiff_t>(demanded), demands.end());
  return viable ? Ics{true, Ics::user_defined, 0} : Ics{};
}

auto Sema::ics(const Ex& a, QualType p, bool constructor_conversion) -> Ics {
  if (!a.ok()) return {};
  // The target parameter can select a function from an overload set ([over.over]).
  if (auto set = address_set(a)) {
    auto f = address_target(p);
    if (!f) return {};
    auto matches = address_matches(*set, *f);
    if (matches.size() != 1) return {};
    QualType t = matches.front().type;
    ExprInfo info = set->address ? ExprInfo{types().pointer(t), ValueCategory::prvalue, 0}
                                 : ExprInfo{t, ValueCategory::lvalue, 0};
    return ics({a.id, a.begin, a.end, info}, p, constructor_conversion);
  }
  if (types().is_reference(p)) {
    TypeRec r = types().rec(p);
    QualType t = r.inner;
    const bool direct_cat = direct_reference_category(a, r);
    const bool function_conversion = types().function_pointer_conversion(a.type(), t);
    const bool class_prvalue = !a.glvalue() && types().is_class(a.type()) &&
                               (r.rvalue_ref || object_cv(t) == Cv::const_);
    if ((direct_cat || class_prvalue) && (same_unqualified(a.type(), t) || function_conversion)) {
      if (!cv_within(object_cv(a.type()), object_cv(t))) return {};
      Ics v = binding({true, 0, function_conversion ? 1 : 0}, r.rvalue_ref, a.cat() != ValueCategory::lvalue,
                      cv_bits(object_cv(t)) - cv_bits(object_cv(a.type())));
      v.function_ref = types().is_function(t);
      if (types().is_pointer(t)) v.yield = types().canonical(Types::unqualified(t));  // [over.ics.rank]/3.2.5
      return v;
    }
    if ((direct_cat || (!a.glvalue() && (r.rvalue_ref || object_cv(t) == Cv::const_))) &&
        array_reference_compatible(a.type(), t)) {
      const int added_cv = cv_bits(object_cv(t)) - cv_bits(object_cv(a.type()));
      return binding({true, 0, same_unqualified(a.type(), t) ? 0 : 1}, r.rvalue_ref,
                     a.cat() != ValueCategory::lvalue, added_cv);
    }
    // [over.ics.ref]/1: binding to a base class subobject is a derived-to-base Conversion.
    if (int d = base_depth(a.type(), t); d && (direct_cat || class_prvalue)) {
      if (!cv_within(object_cv(a.type()), object_cv(t))) return {};
      Ics v = binding({true, 2, 0}, r.rvalue_ref, a.cat() != ValueCategory::lvalue, cv_bits(object_cv(t)) - cv_bits(object_cv(a.type())));
      v.base_depth = d;
      return v;
    }
    // [over.ics.ref]/1, [over.best.ics]/2: through a conversion function [over.match.ref] selects.
    if (constructor_conversion && types().is_class(a.type()) && !reference_related(t, a.type()))
      if (auto through = reference_conversion_ics(a, p)) return *through;
    bool const_ref = object_cv(t) == Cv::const_;
    if (!r.rvalue_ref && !const_ref) return {};
    // [dcl.init.ref]/5.4.4: an rvalue reference binds to no lvalue of a reference-related type.
    // Of another type, the lvalue converts to a temporary first (/5.4.1, /5.4.2).
    if (r.rvalue_ref && a.cat() == ValueCategory::lvalue && reference_related(t, a.type())) return {};
    Ics v = ics(a, Types::unqualified(t), constructor_conversion);  // to a temporary
    if (!v.viable) return v;
    // [dcl.init.ref]/5.4.1 direct-initializes the reference from the selected conversion
    // function's result. Clang keeps a qualifier-dropping sequence until the call is checked.
    if (v.conversion_function != EntityId::none) {
      const ExprInfo result = result_info(v.conversion_result);
      const bool lvalue_to_rvalue_ref = r.rvalue_ref && result.category == ValueCategory::lvalue;
      const bool drops_qualifiers = compatibility() != ast::Compatibility::clang &&
                                    !cv_within(object_cv(result.type), object_cv(t));
      if ((lvalue_to_rvalue_ref || drops_qualifiers) && reference_related(t, result.type)) return {};
    }
    return binding(v, r.rvalue_ref, true, cv_bits(Types::cv(t)));
  }
  QualType to = Types::unqualified(p);
  if (types().is_class(to)) {
    if (initializes(to, a)) return {true, 0, 0};
    // [over.best.ics]/6: a base class object copied from a derived class's, a Conversion.
    if (int d = base_depth(a.type(), to)) {
      Ics v{true, 2, 0};
      v.base_depth = d;
      return v;
    }
    if (constructor_conversion && !types().is_class(a.type())) {
      if (const auto by_constructor = constructor_ics(std::span(&a, 1), to, Construction::copy)) return *by_constructor;
      // The converting constructors of a class template specialization, or constructor templates:
      // copy-initialization as a trial selects among them ([over.match.copy]/1.1, #2129).
      return converting_constructor_ics(a, to);
    }
    // A user-defined conversion through a converting constructor of the target from another
    // class, as `Y(X)` for an `X` argument ([over.best.ics]/4, [over.match.copy]/1.1), or
    // through a conversion function ([over.best.ics]/2, /4).
    if (constructor_conversion) {
      const auto by_constructor = constructor_ics(std::span(&a, 1), to, Construction::copy);
      if (by_constructor && by_constructor->viable) return *by_constructor;
      if (!by_constructor)
        if (const Ics trial = converting_constructor_ics(a, to); trial.viable) return trial;
      if (auto choice = select_conversion(a, to, a.begin)) return conversion_function_ics(*choice);
    }
    return {};
  }
  // A glvalue of type std::nullptr_t is one after the lvalue-to-rvalue conversion ([conv.ptr]/1).
  const bool null_type = types().is(Types::unqualified(types().canonical(a.type())), Builtin::nullptr_t);
  if (types().is_pointer(to) && (null_type || is_null_pointer_constant(a))) return {true, 2, 0};
  if (is_data_member_pointer(to) && (null_type || is_null_pointer_constant(a)))
    return {true, 2, 0};
  // A user-defined conversion: a closure's to a pointer to function ([over.best.ics]/2). Through
  // the one conversion function, the second standard conversion ranks them: identity before a
  // function pointer conversion ([over.ics.rank]/3.3).
  if (auto inv = closure_invoker(a.type(), to)) {
    const bool exact = types().canonical(types().pointer(inv->type)) == types().canonical(Types::unqualified(to));
    return {true, Ics::user_defined, exact ? 0 : 1};
  }
  if (auto inv = generic_invoker(a.type(), to, a.begin, /*demand_definition=*/false)) {
    const bool exact = types().canonical(types().pointer(inv->type)) == types().canonical(to);
    return {true, Ics::user_defined, exact ? 0 : 1};
  }
  QualType from = value_type(a);
  if (constructor_conversion && types().is_class(from))
    if (auto choice = select_conversion(a, to, a.begin)) return conversion_function_ics(*choice);
  if (types().is_class(from) || types().is_void(from)) return {};
  // The pointer type a standard conversion sequence yields ([over.ics.rank]/3.2.5).
  const auto yielding = [&](Ics v) {
    v.yield = types().canonical(to);
    return v;
  };
  if (types().canonical(from) == types().canonical(to)) return types().is_pointer(to) ? yielding({true, 0, 0}) : Ics{true, 0, 0};
  if (types().is_enum(to)) return {};
  if (types().is_enum(from)) {
    if (!is_unscoped_enum(from)) return {};
    if (types().is(to, Builtin::bool_) || types().is_floating(to)) return {true, 2, 0};  // [conv.fpint]
    if (!types().is_integral(to)) return {};
    // [conv.prom]/4, [over.ics.rank]/4.2: with a fixed type, to it is the better promotion.
    if (const EnumRec* er = enum_rec(types().enum_of(from)); er && er->fixed) {
      if (types().canonical(*er->underlying) == types().canonical(to)) return {true, 1, 0};
      if (builtin(sema::promoted(w_->target, *types().builtin_of(*er->underlying))) == to) return {true, 1, 1};
      return {true, 2, 0};
    }
    // [conv.prom]/3: without one, to the type its values need.
    const EnumRec* er = enum_rec(types().enum_of(from));
    QualType p = er && er->promotion ? *er->promotion : builtin(sema::promoted(w_->target, *types().builtin_of(underlying_of(from))));
    bool promotion = types().canonical(p) == types().canonical(to);
    return {true, promotion ? 1 : 2, 0};
  }
  if (types().is_pointer(from) && types().is_pointer(to))
  {
    if (qualification_convertible(from, to)) return yielding({true, 0, 1});
    if (function_indirection_convertible(from, to)) return {true, 0, 1};
    // [conv.ptr]/3, /2, then the qualification conversion [conv.qual] adds the target's qualifiers.
    if (int d = base_depth(types().pointee(from), types().pointee(to));
        d && cv_within(Types::cv(types().pointee(from)), Types::cv(types().pointee(to)))) {
      Ics v = yielding({true, 2, 0});
      v.base_depth = d;
      return v;
    }
    if (!pointer_convertible(from, to)) return {};
    Ics v = yielding({true, 2, 0});
    v.to_void_pointer = true;
    return v;
  }
  if (types().is(to, Builtin::bool_) && types().is_pointer(from)) {
    Ics v{true, 2, 0};
    v.pointer_to_bool = true;  // [conv.bool], [over.ics.rank]/4.1
    return v;
  }
  if (types().is(to, Builtin::bool_) && types().is_arithmetic(from)) return {true, 2, 0};
  // [conv.fpprom]: float to double is a promotion. Other permitted arithmetic
  // conversions have conversion rank, with [over.ics.rank] preferring an equal floating rank.
  const bool from_float = types().is_value_floating(from);
  const bool to_float = types().is_value_floating(to);
  if (from_float && to_float) {
    const Builtin source = *types().builtin_of(from), destination = *types().builtin_of(to);
    if (!ast::implicit_float_conversion(w_->target, source, destination)) return {};
    Ics v{true, source == Builtin::float_ && destination == Builtin::double_ ? 1 : 2, 0};
    v.equal_float_rank = ast::float_rank_compare(w_->target, source, destination) == 0;
    return v;
  }
  if ((from_float && types().is_integral(to)) || (to_float && types().is_integral(from))) return {true, 2, 0};
  if (types().is_complex(to) && types().is_arithmetic(from)) return {true, 2, 0};
  if (types().is_integral(from) && types().is_integral(to)) {
    bool promotion = builtin(sema::promoted(w_->target, *types().builtin_of(from))) == to && !types().is(from, *types().builtin_of(to));
    return {true, promotion ? 1 : 2, 0};
  }
  return {};
}

// [over.ics.list]/7, [dcl.init.list]/3.5: `{}` for a class with a default constructor
// value-initializes it, a user-defined conversion by that constructor; the others, templates
// included, are not candidates. Whether it is explicit or deleted is checked when it initializes.
// None if no single eligible default constructor is known.
auto Sema::empty_list_ics(QualType object) -> std::optional<Ics> {
  const ClassRec* record = class_rec(types().class_of(object));
  if (!record) return std::nullopt;
  int defaults = 0;
  for (const MemberDeclRec& member : record->members) {
    if (!member.is_ctor) continue;
    const TypeRec fn = types().rec(member.type);
    const Candidate c{member.entity, member.type, true, member.is_deleted, nullptr, member.defaults};
    if (c.required(fn.params.size()) != 0) continue;
    // A constructor template whose parameters all have defaults could be a default constructor.
    if (member.is_template) return std::nullopt;
    if (member.ineligible || !trailing_constraints_satisfied(member.constraints)) continue;
    ++defaults;
  }
  if (defaults != 1) return std::nullopt;
  return Ics{true, Ics::user_defined};
}

// [over.ics.list]/7, [over.match.list]/1.2: a class whose list-initialization selects no
// initializer-list constructor converts the list by the constructor it selects, a user-defined
// conversion. Where `constructor_ics` cannot tell without deduction (a class template
// specialization, constructor templates, or class-valued clauses, as `std::pair`'s
// `{k, Counted(v)}`), a trial copy-list-initialization decides, as `converting_constructor_ics`
// does for one argument. A failure it cannot classify leaves the list unranked. The demands the
// trial made are discarded: the initialization it stands for is not performed.
auto Sema::list_constructor_ics(const Braced& list, QualType object) -> std::optional<Ics> {
  if (types().is_dependent(object) ||
      std::ranges::any_of(list.clauses, [&](const Braced::Clause& c) { return c.list || !c.expr.ok() || dependent(c.expr); }))
    return std::nullopt;
  const auto demanded = demands.size();
  const PointerConversion r =
      trial_initialization([&] { return list_init(object_unqualified(object), list, Construction::copy_list); });
  demands.erase(demands.begin() + static_cast<std::ptrdiff_t>(demanded), demands.end());
  if (r == PointerConversion::yes) return Ics{true, Ics::user_defined};
  if (r == PointerConversion::no) return Ics{};
  return std::nullopt;
}

auto Sema::list_ics(const Braced& list, QualType parameter) -> std::optional<Ics> {
  const bool flat = std::ranges::none_of(list.clauses, [](const Braced::Clause& c) { return c.list || c.designated; });
  const QualType object = types().referee(parameter);
  // A prvalue initialized from the list cannot bind a non-const lvalue reference ([dcl.init.ref]/5).
  const bool binds = !types().is_reference(parameter) || types().rec(parameter).rvalue_ref ||
                     object_cv(object) == Cv::const_;
  // [over.ics.list]/9, [over.ics.ref]: a reference to a class binds the temporary the list
  // initializes, so `f(P&&)` ranks above `f(const P&)` ([over.ics.rank]/3.2.3). A single clause of
  // the class or a derived class binds directly, as that clause's own conversion.
  if (types().is_reference(parameter) && types().is_class(object) &&
      !(list.clauses.size() == 1 && !list.clauses.front().list && !list.clauses.front().designated &&
        list.clauses.front().expr.ok() && types().is_class(list.clauses.front().expr.type()))) {
    if (!binds) return Ics{};
    const auto temporary = list_ics(list, object_unqualified(object));
    if (!temporary || !temporary->viable) return temporary;
    return binding(*temporary, types().rec(parameter).rvalue_ref, true, cv_bits(object_cv(object)));
  }
  // [over.ics.list]/6, /9: a reference to "array of N X" binds the temporary array the list
  // initializes, converted by the worst conversion of an element to X; a list longer than N
  // converts to none. (A parameter is never an array itself, [dcl.fct]/5.)
  if (types().is_reference(parameter) && types().is_array(object)) {
    const TypeRec array = types().rec(types().canonical(object));
    if (array.bound_value != ConstId::none && !ins().values.is<ast::VInt>(array.bound_value)) return std::nullopt;
    if (array.bound_value != ConstId::none && list.clauses.size() > array.bound) return Ics{};
    if (!binds) return Ics{};
    Ics worst{true};
    for (const Braced::Clause& c : list.clauses) {
      if (c.designated) return std::nullopt;
      std::optional<Ics> x = c.list ? list_ics(*c.list, array.inner)
                             : c.expr.ok() ? std::optional(ics(c.expr, array.inner))
                                           : std::optional(Ics{});
      if (!x) return std::nullopt;
      if (!x->viable) return Ics{};
      if (better_ics(worst, *x)) worst = *x;
    }
    return binding(worst, types().rec(parameter).rvalue_ref, true, cv_bits(object_cv(object)));
  }
  // [over.ics.list]/5: std::initializer_list<X> takes the worst conversion of an element to X.
  if (const auto element = initializer_list_element(Types::unqualified(types().canonical(object)))) {
    Ics worst{true};
    for (const Braced::Clause& c : list.clauses) {
      if (c.designated) return std::nullopt;
      std::optional<Ics> x = c.list ? list_ics(*c.list, *element)
                             : c.expr.ok() ? std::optional(ics(c.expr, *element, /*constructor_conversion=*/true))
                                           : std::optional(Ics{});
      if (!x) return std::nullopt;
      if (!x->viable) return Ics{};
      if (better_ics(worst, *x)) worst = *x;
    }
    return binds ? worst : Ics{};
  }
  // [over.ics.list]/7: a class whose list-initialization selects an initializer-list constructor
  // ([over.match.list]/1.1) converts by a user-defined conversion sequence with an identity second
  // conversion, whatever its other constructors are. Two such constructors of the class leave the
  // ambiguous conversion sequence, which ranks as a user-defined one ([over.best.ics]/10).
  if (types().is_class(object) && has_user_ctors(object) && !initializer_list_candidates(object, list).empty())
    return binds ? Ics{true, Ics::user_defined} : Ics{};
  if (flat && types().is_class(object) && has_user_ctors(object) &&
      std::ranges::all_of(list.clauses, [&](const Braced::Clause& c) { return c.expr.ok() && !types().is_class(c.expr.type()); })) {
    if (types().is_reference(parameter) && !types().rec(parameter).rvalue_ref && object_cv(object) != Cv::const_)
      return Ics{};
    if (list.clauses.empty())
      if (auto by_default = empty_list_ics(object)) return by_default;
    std::vector<Ex> args;
    for (const Braced::Clause& c : list.clauses) args.push_back(c.expr);
    if (auto by_constructor = constructor_ics(args, object, Construction::copy_list)) return by_constructor;
    return list_constructor_ics(list, object);
  }
  // The same with a class-valued clause, unless the list is a single clause of the class or a
  // derived class, which converts as that clause does ([over.ics.list]/2).
  if (types().is_class(object) && has_user_ctors(object) &&
      std::ranges::none_of(list.clauses, &Braced::Clause::designated) &&
      !(list.clauses.size() == 1 && !list.clauses.front().list && list.clauses.front().expr.ok() &&
        types().is_class(list.clauses.front().expr.type()) &&
        (same_unqualified(list.clauses.front().expr.type(), object) || base_depth(list.clauses.front().expr.type(), object)))) {
    if (types().is_reference(parameter) && !types().rec(parameter).rvalue_ref && object_cv(object) != Cv::const_)
      return Ics{};
    return list_constructor_ics(list, object);
  }
  // [over.ics.list]/10: a scalar from `{}` is the identity conversion, from `{e}` e's conversion.
  // Narrowing does not affect the sequence; it makes the selected initialization ill-formed.
  // A reference to a scalar binds `{e}` as it binds e, and `{}` as a temporary ([over.ics.list]/9).
  if (types().is_scalar(object)) {
    if (!flat || list.clauses.size() > 1) return Ics{};
    if (types().is_member_pointer(object)) return std::nullopt;
    if (list.clauses.empty()) return binds ? Ics{true} : Ics{};
    const Ex& expr = list.clauses.front().expr;
    if (expr.ok() && types().is_class(expr.type())) return std::nullopt;
    return ics(expr, parameter);
  }
  if (std::ranges::any_of(list.clauses, &Braced::Clause::designated) || !types().is_class(object))
    return std::nullopt;
  // [over.ics.list]/8: an aggregate that the list can initialize ([dcl.init.aggr]) converts by a
  // user-defined conversion sequence with an identity second conversion. Each clause initializes
  // its field, a nested list by its own list-initialization; the field conversions establish
  // viability, and neither their ranks nor narrowing rank the list.
  const EntityId entity = types().class_of(object);
  const bool single_class_clause = list.clauses.size() == 1 && !list.clauses.front().list &&
                                   list.clauses.front().expr.ok() && types().is_class(list.clauses.front().expr.type());
  // A class template specialization, its constructors or fields known once it is instantiated:
  // the trial list-initialization instantiates it and decides.
  if (w_->entities.rec(entity).templ != EntityId::none) {
    if (single_class_clause) return std::nullopt;
    if (types().is_reference(parameter) && !types().rec(parameter).rvalue_ref && object_cv(object) != Cv::const_)
      return Ics{};
    return list_constructor_ics(list, object);
  }
  const ClassRec* record = class_rec(entity);
  if (!record || record->union_ || record->closure || record->user_ctors || !record->bases.empty() ||
      !std::ranges::all_of(record->fields, [&](const FieldRec& f) {
        return record->access_of(f.entity) == ast::Access::public_ && !types().is_reference(f.type) &&
               !types().is_member_pointer(f.type) && !types().is_array(f.type) &&
               (types().is_scalar(f.type) || types().is_class(f.type));
      }))
    return std::nullopt;
  // A single clause of the class or a derived class is the copy, [over.ics.list]/3.
  if (list.clauses.size() == 1 && !list.clauses.front().list && list.clauses.front().expr.ok() &&
      types().is_class(list.clauses.front().expr.type()))
    return std::nullopt;
  if (list.clauses.size() > record->fields.size()) return Ics{};
  for (std::size_t i = 0; i < list.clauses.size(); ++i) {
    const Braced::Clause& c = list.clauses[i];
    const QualType field = record->fields[i].type;
    if (c.list) {
      const auto nested = list_ics(*c.list, field);
      if (!nested) return std::nullopt;
      if (!nested->viable) return Ics{};
      continue;
    }
    if (!c.expr.ok()) return Ics{};
    // A non-class clause of an aggregate field can initialize its first member by brace elision
    // ([dcl.init.aggr]/16), and a class-valued clause of a scalar field needs a conversion
    // function: both are outside this slice.
    if (types().is_class(field) ? !types().is_class(c.expr.type()) && is_aggregate(field)
                                : types().is_class(c.expr.type()))
      return std::nullopt;
    if (!ics(c.expr, field, /*constructor_conversion=*/true).viable) return Ics{};
  }
  // [dcl.init.aggr]/5: an omitted class field is copy-initialized from `{}`.
  for (std::size_t i = list.clauses.size(); i < record->fields.size(); ++i)
    if (types().is_class(record->fields[i].type) && !record->fields[i].dmi) return std::nullopt;
  return binds ? Ics{true, Ics::user_defined} : Ics{};
}

auto Sema::constructor_template_guide(const ast::DeclSema& ctor, std::span<const ast::TemplateParamSema> outer, QualType self) -> std::optional<ast::DeclSema> {
  const std::vector<ast::TemplateParamSema> own = ins().seqs.elements(ctor.template_params);
  if (own.empty() || outer.empty()) return std::nullopt;
  const u16 depth = outer[0].depth, inner = own[0].depth;
  if (inner <= depth) return std::nullopt;
  Templates t = templates();
  Bindings b;
  b.levels.resize(inner + 1);
  for (const TemplateArg& a : t.own_args(outer)) b.levels[depth].push_back(a);
  std::vector<ast::TemplateParamSema> ps(outer.begin(), outer.end());
  for (const ast::TemplateParamSema& p : own) {
    ast::TemplateParamSema q = p;
    q.depth = depth;
    q.index = u16(ps.size());
    if (p.kind == TemplateArgKind::template_) return std::nullopt;
    if (p.kind == TemplateArgKind::type) {
      q.type = types().template_param(depth, q.index, p.pack != 0);
      if (p.has_default) {
        auto d = t.substitute(p.default_.type, b);
        if (d) q.default_.type = *d;
        else q.has_default = 0;
      }
    } else {
      auto pt = t.substitute(p.type, b);
      if (!pt) return std::nullopt;
      q.type = *pt;
      q.has_default = 0;  // BOOTSTRAP: a value default of a constructor template is not substituted yet
    }
    b.levels[inner].push_back(t.own_args(std::span(&q, 1)).front());
    ps.push_back(q);
  }
  auto fn = t.substitute(ctor.type, b);
  if (!fn) return std::nullopt;
  const TypeRec fr = types().rec(*fn);
  ast::DeclSema g = ctor;
  g.entity = EntityId::none;
  g.type = types().function(self, fr.params, fr.variadic, LangLinkage::cxx);
  g.template_params = ins().intern_seq(std::span<const ast::TemplateParamSema>(ps));
  g.has_trailing_return = false;
  g.constraints = ConstId::none;
  if (ctor.constraints != ConstId::none) {
    auto c = t.substitute_constraint(ctor.constraints, b);
    if (!c) return std::nullopt;
    g.constraints = *c;
  }
  g.explicit_condition = ConstId::none;
  if (ctor.explicit_condition != ConstId::none) {
    auto c = t.substitute_constraint(ctor.explicit_condition, b);
    if (!c) return std::nullopt;
    g.explicit_condition = *c;
  }
  return g;
}

void Sema::record_deduction_rejection(CandidateRejections& report, EntityId entity,
                                      std::optional<engine::DiagnosticRange> source, NameId name,
                                      const CallDeductionFailure& failure, std::span<const ArgShape> shapes) {
  const auto reject = [&](Diag reason, const auto&... details) {
    record_rejection(report, {entity, reason, {arg(name), arg(details)...}, ConstId::none, source});
  };
  const auto written_count = [&](std::size_t count) {
    return u64(report.written_arguments(count));
  };
  const bool object = report.explicit_object && failure.index == 0;
  using enum CallDeductionFailure::Kind;
  if (report.implicit_allocation_size && failure.index == 0 &&
      (failure.kind == argument || failure.kind == conflicting_types)) {
    reject(Diag::candidate_deduction_allocation_size);
    return;
  }
  switch (failure.kind) {
    case too_few:
      reject(Diag::candidate_too_few, written_count(failure.index), written_count(shapes.size()));
      break;
    case too_many:
      reject(Diag::candidate_too_many, written_count(failure.index), written_count(shapes.size()));
      break;
    case argument:
      if (object) reject(Diag::candidate_deduction_object);
      else if (shapes[failure.index].deducible)
        reject(Diag::candidate_deduction_argument, written_count(failure.index + 1), shapes[failure.index].type);
      else
        reject(Diag::candidate_deduction_untyped_argument, written_count(failure.index + 1));
      break;
    case conflicting_types:
      if (object)
        reject(Diag::candidate_deduction_object_conflict, failure.conflict->earlier, failure.conflict->current);
      else
        reject(Diag::candidate_deduction_conflict, written_count(failure.index + 1),
               failure.conflict->current, failure.conflict->earlier);
      break;
    case other: reject(Diag::candidate_deduction); break;
  }
}

namespace {
// A copy of a braced-init-list, to stand as a call argument of its own.
std::unique_ptr<Braced> copy_braced(const Braced& b) {
  auto r = std::make_unique<Braced>();
  r->begin = b.begin;
  r->end = b.end;
  for (const Braced::Clause& c : b.clauses)
    r->clauses.push_back({c.expr, c.list ? copy_braced(*c.list) : nullptr, c.designator, c.designated, c.begin,
                          c.direct_list});
  return r;
}
}  // namespace

auto Sema::aggregate_deduction_parameters(const ClassRec& pattern, std::span<const ast::BaseSpec> bases,
                                          std::span<const Ex> args, std::span<const NameId> designators,
                                          bool parenthesized) -> std::optional<AggregateGuide> {
  // An aggregate element: a direct base or a non-static data member, in declaration order
  // ([dcl.init.aggr]/2), or an element of an array.
  struct Element {
    QualType type;
    bool pack = false;
    NameId name{};
  };
  std::vector<Element> top;
  for (const ast::BaseSpec& b : bases) top.push_back({b.type, b.is_pack_expansion != 0});
  for (const FieldRec& f : pattern.fields) {
    top.push_back({f.type, false, f.name});
    if (pattern.union_ && designators.empty()) break;  // a union's list initializes its first member
  }
  const auto is_string = [&](const Ex& x) {
    return x.ok() && types().is_array(x.type()) && bool(as<ast::Literal>(x));
  };
  // T_i for element type `declared` initialized by `x`: a reference to an array initialized by a
  // braced-init-list or a string literal, else the declared type.
  const auto parameter = [&](QualType declared, const Ex& x) {
    if (types().is_array(declared)) {
      if (is_braced(x)) return types().rvalue_ref(declared);
      if (is_string(x)) return types().lvalue_ref(types().add_cv(declared, Cv::const_));
    }
    return declared;
  };
  AggregateGuide guide;
  std::vector<QualType>& params = guide.params;
  if (!designators.empty()) {
    // Each designated-initializer-clause initializes the member it names ([dcl.init.aggr]/3.1).
    for (std::size_t i = 0; i < args.size(); ++i) {
      auto e = std::ranges::find_if(top, [&](const Element& m) {
        return m.name == designators[i] && m.name != NameId{};
      });
      if (e == top.end() || e->pack) return std::nullopt;
      params.push_back(parameter(e->type, args[i]));
    }
    return guide;
  }
  std::size_t i = 0;  // the next initializer
  // The elements of `list` the initializers from `i` on initialize, brace elision assumed except
  // for a dependent element ([dcl.init.aggr]/16, [over.match.class.deduct]/1).
  const auto place = [&](this const auto& self, std::span<const Element> list) -> void {
    for (std::size_t k = 0; k < list.size() && i < args.size(); ++k) {
      const Element& e = list[k];
      if (e.pack) {
        // A pack that is not trailing corresponds to no initializer; the trailing one to all the
        // remaining ones.
        if (&e != &top.back()) {
          guide.skipped_packs.push_back(types().pack_expansion(e.type));
          continue;
        }
        i = args.size();
        return;
      }
      const Ex& x = args[i];
      const QualType t = e.type;
      const TypeRec r = types().rec(types().canonical(t));
      bool elide = false;
      std::vector<Element> sub;
      if (!parenthesized && !is_braced(x)) {
        if (r.kind == TypeKind::array) {
          // An array with a value-dependent bound is not elided into, nor one a string literal
          // initializes.
          const bool dependent_bound = r.bound_value == ConstId::none || ins().values.is_dependent(r.bound_value);
          if (!dependent_bound && !is_string(x)) {
            elide = true;
            sub.assign(std::min<u64>(r.bound, args.size() - i), Element{r.inner});
          }
        } else if (!types().is_dependent(t) && types().is_class(t) && is_complete(t) && is_aggregate(t) &&
                   !ics(x, t).viable) {
          elide = true;
          for (const auto& m : elements(t)) sub.push_back({m.type, false, m.name});
        }
      }
      if (elide) {
        self(std::span<const Element>(sub));
        continue;
      }
      params.push_back(parameter(t, x));
      ++i;
    }
  };
  place(std::span<const Element>(top));
  if (i < args.size()) return std::nullopt;  // an initializer without an element
  // The packs after the last initializer, the trailing one's parameter included.
  for (std::size_t k = 0; k < top.size(); ++k) {
    if (!top[k].pack) continue;
    const QualType expansion = types().pack_expansion(top[k].type);
    if (k + 1 == top.size()) params.push_back(expansion);
    else if (!std::ranges::contains(guide.skipped_packs, expansion)) guide.skipped_packs.push_back(expansion);
  }
  return guide;
}

auto Sema::deduce_class_type(EntityId templ, std::vector<Ex> args, const Braced* list,
                            Construction form, u32 at, u32 end) -> std::optional<QualType> {
  const NameId name = w_->entities.rec(templ).name;
  const auto failure = [&](Diag kind) {
    const auto location = diagnostic_location(at);
    engine::Diagnostic diagnostic{location, diag_id(kind), {arg(name)}};
    if (end > at) diagnostic.range = engine::DiagnosticRange{location, end - at};
    return diagnostic;
  };
  // A nested braced-init-list is an argument of its own ([over.match.list]), held until deduction
  // ends; the caller's own list arguments stay.
  std::vector<NameId> designators;
  struct Release {
    Sema* s;
    std::vector<Ex> lists;
    ~Release() {
      for (const Ex& a : lists) s->take_braced_list(a);
    }
  } release{this, {}};
  if (list) {
    for (const Braced::Clause& c : list->clauses) {
      if (c.designated) designators.push_back(c.designator);
      if (c.list) release.lists.push_back(braced_argument(copy_braced(*c.list)));
      args.push_back(c.list ? release.lists.back() : c.expr);
    }
    // A designated-initializer-list initializes an aggregate only ([dcl.init.list]/3.1).
    if (!designators.empty() && designators.size() != list->clauses.size()) {
      diag(list->begin, Diag::not_supported, lex::Tk::l_brace);
      return std::nullopt;
    }
  }
  if (std::ranges::any_of(args, [](const Ex& a) { return !a.ok(); })) return std::nullopt;
  if (any_dependent(args)) return builtin(Builtin::dependent);
  auto head = q_->template_decl(templ);
  // The guides' template parameters have the default arguments of every declaration of the
  // template ([temp.param]/12, [over.match.class.deduct]/1.1).
  if (head) head = with_template_defaults(*head, {});
  const std::vector<ast::TemplateParamSema> params =
      head ? ins().seqs.elements(head->template_params) : std::vector<ast::TemplateParamSema>{};
  if (params.empty()) {
    emit_diagnostic(failure(Diag::class_deduction_failed));
    return std::nullopt;
  }
  Templates t = templates();
  const QualType self = types().class_type(class_specialization(templ, t.own_args(params)));
  // The guides, each with its kind, its parameters' default arguments, and the class template's
  // own constraints it must also satisfy ([over.match.class.deduct]/1.1).
  struct Guide {
    ast::DeclSema decl;
    GuideKind kind;
    std::vector<NodeId> defaults;
    ConstId class_constraints = ConstId::none;
    EntityId origin = EntityId::none;
    std::optional<engine::DiagnosticRange> source = std::nullopt;
    // The aggregate candidate's parameter packs for pack elements that are not trailing.
    std::vector<QualType> empty_packs = {};
  };
  std::deque<Guide> guides;
  auto implicit = [&](QualType fn, std::vector<NodeId> defaults, bool is_explicit, ConstId constraints,
                      GuideKind kind, EntityId origin = EntityId::none) {
    ast::DeclSema g = *head;
    g.entity = EntityId::none;
    g.kind = ast::DeclKind::function;
    g.type = fn;
    g.params = {};
    g.has_trailing_return = false;
    g.is_explicit = is_explicit;
    g.explicit_condition = ConstId::none;
    g.constraints = constraints;
    guides.push_back({g, kind, std::move(defaults), head->constraints, origin});
  };
  if (const ClassRec* cr = class_rec(types().class_of(self)); cr && cr->defined) {
    for (const MemberDeclRec& m : cr->members) {
      if (!m.is_ctor) continue;
      if (m.is_template) {
        auto td = q_->template_decl(m.entity);
        auto g = td ? constructor_template_guide(*td, params, self) : std::nullopt;
        if (!g) continue;
        g->is_explicit = g->is_explicit || m.is_explicit;
        guides.push_back({*g, GuideKind::constructor_template, m.defaults, head->constraints, m.entity});
      } else {
        const TypeRec fr = types().rec(m.type);
        implicit(types().function(self, fr.params, fr.variadic, LangLinkage::cxx), m.defaults, m.is_explicit,
                 m.constraints, GuideKind::constructor, m.entity);
      }
    }
    if (!cr->user_ctors) implicit(types().function(self, {}, false, LangLinkage::cxx), {}, false, ConstId::none,
                                  GuideKind::constructor);
  } else {
    implicit(types().function(self, {}, false, LangLinkage::cxx), {}, false, ConstId::none, GuideKind::constructor);
  }
  // The copy deduction candidate, `C(C<T...>) -> C<T...>` ([over.match.class.deduct]/1.3).
  implicit(types().function(self, std::span(&self, 1), false, LangLinkage::cxx), {}, false, ConstId::none,
           GuideKind::copy);
  const std::vector<DeductionGuide> user_guides = q_->deduction_guides(templ);
  for (const DeductionGuide& g : user_guides) {
    std::vector<NodeId> defaults;  // only whether there is one matters here ([over.match.viable]/2.3)
    for (std::uint8_t d : g.defaulted) defaults.push_back(d ? NodeId{} : NodeId::none);
    guides.push_back({g.decl, GuideKind::user, std::move(defaults), ConstId::none, EntityId::none, g.source});
  }
  // The aggregate deduction candidate, for a non-empty braced-init-list or parenthesized
  // expression-list and a class template without deduction-guides whose definition is an
  // aggregate, a dependent base assumed to be neither virtual nor polymorphic
  // ([over.match.class.deduct]/1).
  const bool parenthesized = !list && form == Construction::direct && !args.empty();
  if (const ClassRec* cr = class_rec(types().class_of(self));
      cr && cr->defined && user_guides.empty() && (parenthesized || (list && !list->clauses.empty())) &&
      is_aggregate_class(*cr)) {
    std::vector<ast::BaseSpec> bases;
    if (auto written = q_->class_base_pattern(types().class_of(self))) bases = std::move(*written);
    else
      for (const BaseRec& b : cr->bases) bases.push_back({types().class_type(b.cls), b.access, b.virtual_, 0});
    const auto aggregate_base = [](const ast::BaseSpec& b) {
      return b.access == ast::Access::public_ && !b.is_virtual;
    };
    if (std::ranges::all_of(bases, aggregate_base))
      if (auto ag = aggregate_deduction_parameters(*cr, bases, args, designators, parenthesized)) {
        implicit(types().function(self, ag->params, false, LangLinkage::cxx), {}, false, ConstId::none,
                 GuideKind::aggregate);
        guides.back().empty_packs = std::move(ag->skipped_packs);
      }
  }
  if (!designators.empty() && (guides.empty() || guides.back().kind != GuideKind::aggregate)) {
    emit_diagnostic(failure(Diag::class_deduction_failed));
    return std::nullopt;
  }
  auto unsatisfied = [&](ConstId c, std::span<const TemplateArg> targs, u16 depth) -> std::optional<ConstId> {
    if (c == ConstId::none) return std::nullopt;
    auto nf = t.substitute_for_satisfaction(c, Bindings::of(depth, targs));
    auto sat = nf ? q_->satisfied(*nf) : std::optional<bool>(false);
    if (!sat || *sat) return std::nullopt;
    return nf.value_or(ConstId::none);
  };
  CandidateRejections evidence;
  CandidateRejections implicit_evidence;
  // An initializer-list guide: its first parameter is std::initializer_list<E> or a reference to
  // one, and any others have default arguments ([dcl.init.list]/2).
  const auto initializer_list_guide = [&](const Guide& g) {
    const auto ps = types().rec(g.decl.type).params;
    if (ps.empty() || !initializer_list_element(Types::unqualified(types().canonical(types().referee(ps.front())))))
      return false;
    for (std::size_t i = 1; i < ps.size(); ++i)
      if (i >= g.defaults.size() || g.defaults[i] == NodeId::none) return false;
    return true;
  };
  // The guides as constructors of a hypothetical class, for `call_args` ([over.match.class.deduct]/1);
  // with `list_phase`, the initializer-list guides only ([over.match.list]/1.1).
  const auto candidates = [&](std::span<const Ex> call_args, bool list_phase, CandidateRejections& rejected,
                              CandidateRejections& rejected_implicit) {
    std::vector<ArgShape> shapes;
    for (const Ex& a : call_args) shapes.push_back(argument_shape(a));
    std::vector<Candidate> cands;
    for (const Guide& g : guides) {
      if (list_phase && !initializer_list_guide(g)) continue;
      auto& report = g.origin != EntityId::none || g.source ? rejected : rejected_implicit;
      const auto reject = [&](Diag reason, ConstId constraint, const auto&... details) {
        record_rejection(report, {g.origin, reason, {arg(name), arg(details)...}, constraint, g.source});
      };
      // Copy-initialization excludes a known explicit guide before deduction and constraints
      // ([over.match.copy]/1.1, [over.match.class.deduct]/1).
      if (form == Construction::copy && g.decl.explicit_condition == ConstId::none && g.decl.is_explicit) {
        reject(Diag::guide_explicit_copy, ConstId::none);
        continue;
      }
      const std::vector<ast::TemplateParamSema> gps = ins().seqs.elements(g.decl.template_params);
      Candidate k{EntityId::none, g.decl.type, true, false, nullptr, g.defaults, g.decl.is_explicit};
      if (!gps.empty()) {
        CallDeductionFailure deduction;
        auto targs = t.deduce_call(g.decl, shapes, {}, g.defaults, &deduction, g.kind == GuideKind::aggregate);
        if (!targs) {
          record_deduction_rejection(report, g.origin, g.source, name, deduction, shapes);
          continue;
        }
        // Unsatisfied associated constraints fail deduction ([temp.deduct.general]/5).
        auto constraint = unsatisfied(g.decl.constraints, *targs, gps[0].depth);
        if (!constraint)
          constraint = unsatisfied(g.class_constraints, std::span(*targs).first(std::min(targs->size(), params.size())),
                                   gps[0].depth);
        if (constraint) {
          reject(Diag::candidate_constraints, *constraint);
          continue;
        }
        auto st = t.specialization_type(g.decl, *targs);
        if (!st) {
          reject(Diag::candidate_substitution, ConstId::none);
          continue;
        }
        // A pack element that is not trailing inserts its parameter pack where it is, matched by no
        // argument: an element of it leaves a parameter without one ([over.match.class.deduct]/1).
        if (!g.empty_packs.empty()) {
          ast::DeclSema packs = g.decl;
          packs.type = types().function(self, g.empty_packs, false, LangLinkage::cxx);
          auto expanded = t.specialization_type(packs, *targs);
          if (!expanded || !types().rec(*expanded).params.empty()) {
            const std::size_t inserted = expanded ? types().rec(*expanded).params.size() : 0;
            reject(Diag::candidate_too_few, ConstId::none, u64(types().rec(*st).params.size() + inserted),
                   u64(call_args.size()));
            continue;
          }
        }
        k.type = *st;
        k.pattern = &g.decl;
        // The aggregate candidate's trailing pack can be longer than the initializers left for it:
        // the elements without one are initialized as omitted ones ([dcl.init.aggr]/5).
        if (g.kind == GuideKind::aggregate) {
          const std::size_t n = types().rec(*st).params.size();
          k.defaults.assign(n, NodeId::none);
          for (std::size_t j = call_args.size(); j < n; ++j) k.defaults[j] = NodeId{};
        }
        if (g.decl.explicit_condition != ConstId::none) {
          auto is_explicit = explicit_specialization(g.decl, *targs);
          if (!is_explicit) {
            reject(Diag::guide_explicit_substitution, ConstId::none);
            continue;
          }
          k.is_explicit = *is_explicit;
        }
      } else {
        TypeRec fr = types().rec(g.decl.type);
        const auto required = k.required(fr.params.size());
        if (call_args.size() < required) {
          reject(Diag::candidate_too_few, ConstId::none, u64(required), u64(call_args.size()));
          continue;
        }
        if (call_args.size() > fr.params.size() && !fr.variadic) {
          reject(Diag::candidate_too_many, ConstId::none, u64(fr.params.size()), u64(call_args.size()));
          continue;
        }
        if (!trailing_constraints_satisfied(g.decl.constraints)) {
          reject(Diag::candidate_constraints, g.decl.constraints);
          continue;
        }
      }
      // Copy-initialization considers only converting guides ([over.match.copy]/1.1).
      if (form == Construction::copy && k.is_explicit) {
        reject(Diag::guide_explicit_copy, ConstId::none);
        continue;
      }
      k.guide = g.kind;
      k.guide_entity = g.origin;
      k.guide_source = g.source;
      cands.push_back(std::move(k));
    }
    return cands;
  };
  // [over.match.list]/1.1: a non-empty braced-init-list is first the single argument of the
  // initializer-list guides; the others are considered only when none of them is viable, so
  // their deduction cannot fail the initialization ([over.match.class.deduct]/1).
  std::optional<std::size_t> from_list;
  std::vector<Candidate> cands;
  if (list && !list->clauses.empty() && designators.empty() &&
      std::ranges::any_of(guides, initializer_list_guide)) {
    release.lists.push_back(braced_argument(copy_braced(*list)));
    const std::array whole{release.lists.back()};
    CandidateRejections ignored;
    cands = candidates(whole, true, ignored, ignored);
    const std::array whole_list{braced_list(whole.front())};
    if (!cands.empty()) {
      auto chosen = resolve(cands, whole, at, name, std::nullopt, std::nullopt, whole_list, false,
                            /*defer_no_viable=*/true, std::nullopt, &ignored, end);
      if (chosen) from_list = *chosen;
      else if (chosen.error() != OverloadFailure::no_viable) return std::nullopt;
    }
  }
  if (!from_list) cands = candidates(args, false, evidence, implicit_evidence);
  std::vector<const Braced*> lists;
  if (std::ranges::any_of(args, [&](const Ex& a) { return is_braced(a); }))
    for (const Ex& a : args) lists.push_back(braced_list(a));
  auto chosen = from_list ? std::expected<std::size_t, OverloadFailure>(*from_list)
                          : resolve(cands, args, at, name, std::nullopt, std::nullopt, lists, false,
                                    /*defer_no_viable=*/true, std::nullopt, &evidence, end);
  if (!chosen) {
    if (chosen.error() == OverloadFailure::no_viable) {
      auto diagnostic = failure(Diag::class_deduction_failed);
      add_candidate_notes(diagnostic, evidence.entries.empty() ? implicit_evidence : evidence);
      diagnostic.notes.push_back({{}, diag_id(Diag::guide_deduction_help), {}, true});
      emit_diagnostic(std::move(diagnostic));
    }
    return std::nullopt;
  }
  const Candidate& k = cands[*chosen];
  // [over.match.list]: copy-list-initialization that selects an explicit guide is ill-formed.
  if (form == Construction::copy_list && k.is_explicit) {
    auto diagnostic = failure(Diag::class_deduction_explicit);
    auto source = k.guide_source;
    if (!source && k.guide_entity != EntityId::none)
      if (const auto loc = q_->diagnostic_declaration(k.guide_entity)) source = engine::DiagnosticRange{*loc, 1};
    diagnostic.notes.push_back({source, diag_id(Diag::guide_explicit_selected), {}});
    diagnostic.notes.push_back({{}, diag_id(Diag::guide_direct_list_help), {}, true});
    emit_diagnostic(std::move(diagnostic));
    return std::nullopt;
  }
  const QualType result = types().rec(k.type).inner;
  if (!types().is_class(result) || w_->entities.rec(types().class_of(result)).templ != templ) {
    diag(at, Diag::deduction_guide_result, name);
    return std::nullopt;
  }
  return Types::unqualified(result);
}

auto Sema::construct_from_list(QualType t, const Braced& b, Construction form, ConstructorDestination destination) -> Ex {
  std::vector<Ex> args;
  // A nested braced-init-list is an argument of its own ([over.match.list]/1.2), which
  // copy-list-initializes its parameter ([dcl.init.list]/3.7); held until the call is built.
  std::vector<Ex> nested;
  for (const Braced::Clause& c : b.clauses) {
    if (c.designated) {
      diag(c.begin, Diag::not_supported, lex::Tk::l_brace);
      for (const Ex& a : nested) take_braced_list(a);
      return {NodeId::none, b.begin, b.end};
    }
    if (c.list) nested.push_back(braced_argument(copy_braced(*c.list)));
    args.push_back(c.list ? nested.back() : c.expr);
  }
  Ex r = construct(t, std::move(args), b.begin, b.end, form, destination);
  for (const Ex& a : nested) take_braced_list(a);
  return r;
}

auto Sema::construct(QualType t, std::vector<Ex> args, u32 begin, u32 end, Construction form, ConstructorDestination destination) -> Ex {
  Ex fail{NodeId::none, begin, end};
  const InheritedTarget only = std::exchange(inherited_target_, {});
  const bool list = form == Construction::direct_list || form == Construction::copy_list;
  const bool copy_init = form == Construction::copy;
  const bool polymorphic_base = destination == ConstructorDestination::polymorphic_base;
  const bool lambda_result = destination == ConstructorDestination::lambda_result;
  if (std::ranges::any_of(args, [](const Ex& a) { return !a.ok(); })) return fail;
  if (types().is_dependent(t) || any_dependent(args))
    return dependent_node(args, begin, end, types().is_dependent(t) ? std::nullopt : std::optional(Types::unqualified(t)));
  if (!require_complete(t, begin) ||
      ((destination == ConstructorDestination::object || lambda_result) && !require_concrete_object(t, begin)) ||
      (!polymorphic_base && !lambda_result && !require_supported_virtual_layout(t, begin))) return fail;
  QualType ut = Types::unqualified(t);
  EntityId c = types().class_of(ut);
  const ClassRec* cr = class_rec(c);
  if (!cr) return fail;
  // [dcl.init.general]/17.6.1: a prvalue of the class itself initializes the object directly.
  // Delegation requires a constructor, and a base is a potentially-overlapping subobject.
  if (destination == ConstructorDestination::object && !list && args.size() == 1 &&
      !args[0].glvalue() && initializes(ut, args[0])) return args[0];
  std::vector<Candidate> cands;
  std::vector<EntityId> ents;
  bool user_copy = false;
  std::deque<ast::DeclSema> patterns;
  std::vector<ArgShape> shapes;
  for (const Ex& a : args)
    shapes.push_back(argument_shape(a));
  for (const MemberDeclRec& m : cr->members)
    if (m.is_ctor && m.is_template) {
      // Copy-initialization excludes a known explicit constructor template before deduction
      // and associated-constraint satisfaction ([over.match.copy]/1.1, [temp.deduct.general]/5).
      if (copy_init && m.is_explicit) continue;
      // A constructor template: the specialization deduction gives ([temp.over]/1), never a
      // copy constructor ([class.copy.ctor]/5).
      auto tmpl = q_->template_decl(m.entity);
      if (!tmpl) continue;
      if (copy_init && tmpl->explicit_condition == ConstId::none && tmpl->is_explicit) continue;
      const ast::DeclSema& td = patterns.emplace_back(*tmpl);
      Templates t = templates();
      auto targs = t.deduce_call(td, shapes, {}, m.defaults);
      if (!targs) continue;
      // Unsatisfied associated constraints fail deduction ([temp.deduct.general]/5), before the
      // explicit-specifier is substituted.
      if (td.constraints != ConstId::none) {
        std::vector<ast::TemplateParamSema> ps = ins().seqs.elements(td.template_params);
        auto nf = t.substitute_for_satisfaction(td.constraints, Bindings::of(ps.empty() ? 0 : ps[0].depth, *targs));
        auto sat = nf ? q_->satisfied(*nf) : std::optional<bool>(false);
        if (sat && !*sat) continue;
      }
      auto st = t.specialization_type(td, *targs);
      if (!st) continue;
      Candidate k{EntityId::none, *st, true, m.is_deleted, &td, m.defaults, m.is_explicit || td.is_explicit};
      k.is_consteval = (td.flags & decl_flag::consteval_) != 0;
      // A value-dependent explicit-specifier is substituted after deduction, and the
      // specialization leaves a context that admits only converting constructors
      // ([over.match.funcs.general]/8).
      if (td.explicit_condition != ConstId::none) {
        auto is_explicit = explicit_specialization(td, *targs);
        if (!is_explicit) continue;
        k.is_explicit = *is_explicit;
      }
      if (copy_init && (k.is_explicit || types().rec(*st).params.empty() || k.required(types().rec(*st).params.size()) > 1)) continue;
      // [class.copy.ctor]/5: never `S(S)`, a constructor taking its own class by value.
      if (TypeRec sr = types().rec(*st); sr.params.size() == 1 && Types::unqualified(types().canonical(sr.params[0])) == ut) continue;
      k.entity = specialization(td, *targs, *st);
      cands.push_back(std::move(k));
    } else if (m.is_ctor) {
      TypeRec fr = types().rec(m.type);
      // [over.match.funcs.general]/8: a defaulted move constructor defined as deleted is no candidate.
      if (m.is_deleted && m.defaulted == CopyState::deleted && !fr.params.empty() &&
          types().rec(fr.params.front()).rvalue_ref) continue;
      Candidate k{m.entity, m.type, true, m.is_deleted, nullptr, m.defaults, m.is_explicit};
      k.is_consteval = m.is_consteval;
      k.constraints = m.constraints;
      const std::size_t required = k.required(fr.params.size());
      // A user-declared copy constructor suppresses the implicit one even when it is not a
      // candidate ([class.copy.ctor]/6, [over.match.viable]/3).
      user_copy = user_copy || is_copy_ctor(fr, ut, required);
      // Copy-initialization converts with a constructor that takes one argument ([class.conv.ctor]).
      // Filter candidate eligibility and arity ([over.match.viable]/2) before checking constraints (/3).
      if (copy_init && (m.is_explicit || fr.params.empty() || required > 1)) continue;
      if (args.size() < required || (args.size() > fr.params.size() && !fr.variadic)) continue;
      if (m.ineligible || !trailing_constraints_satisfied(m.constraints)) continue;
      cands.push_back(std::move(k));
    }
  // Inherited constructors ([namespace.udecl]/3, [over.match.funcs.general]/8): each base
  // constructor a using-declaration names is a candidate as though it were this class's, unless
  // one of this class's own constructors has the same parameter-type-list (/11). A base's own
  // inherited constructors are among those it names, unless the base hides them. `inherited`
  // maps a candidate's index to its paths: the direct base first, the class declaring it last.
  struct InheritedPaths {
    std::vector<std::vector<EntityId>> paths;
    std::optional<std::size_t> virtual_root;
  };
  std::map<std::size_t, InheritedPaths> inherited;
  struct Inheriting {
    std::vector<EntityId> path;
    std::vector<const ClassRec*> hiding;  // the classes on the way, whose constructors hide
    std::optional<std::size_t> virtual_root;
  };
  const auto virtual_step = [](const ClassRec& from, EntityId to) {
    return std::ranges::any_of(from.bases, [&](const BaseRec& base) {
      return base.cls == to && base.virtual_;
    });
  };
  const auto add_inherited = [&](Candidate candidate, const Inheriting& route) {
    if (route.virtual_root) {
      // [class.inhctor.init]/2, [class.mi]/4: the same suffix from the last virtual base
      // reaches one subobject. Keep each path to initialize its other bases and fields.
      const auto suffix = std::span(route.path).subspan(*route.virtual_root);
      for (auto& [index, existing] : inherited) {
        if (cands[index].entity != candidate.entity || !existing.virtual_root) continue;
        if (!std::ranges::equal(suffix, std::span(existing.paths.front()).subspan(*existing.virtual_root))) continue;
        existing.paths.push_back(route.path);
        return;
      }
    }
    candidate.inherited = true;
    inherited.emplace(cands.size(), InheritedPaths{{route.path}, route.virtual_root});
    cands.push_back(std::move(candidate));
  };
  std::vector<Inheriting> work;
  for (const EntityId base : cr->inheriting_bases)
    work.push_back({{base}, {cr}, virtual_step(*cr, base) ? std::optional<std::size_t>(0) : std::nullopt});
  while (!work.empty()) {
    const Inheriting at = std::move(work.back());
    work.pop_back();
    const EntityId base = at.path.back();
    const ClassRec* br = class_rec(base);
    if (!br) continue;
    for (const EntityId next : br->inheriting_bases) {
      Inheriting further = at;
      if (virtual_step(*br, next)) further.virtual_root = further.path.size();
      further.path.push_back(next);
      further.hiding.push_back(br);
      work.push_back(std::move(further));
    }
    const QualType bt = types().class_type(base);
    const auto hidden_by = [&](const ClassRec* own_class, const TypeRec& fr) {
      const auto same = [&](QualType type) {
        const TypeRec own = types().rec(type);
        return own.variadic == fr.variadic && std::ranges::equal(own.params, fr.params, {}, [&](QualType t) {
          return types().canonical(t);
        }, [&](QualType t) { return types().canonical(t); });
      };
      if (fr.params.empty() && !fr.variadic && !own_class->user_ctors) return true;  // the implicit default constructor
      return std::ranges::any_of(own_class->members, [&](const MemberDeclRec& own) { return own.is_ctor && !own.is_template && same(own.type); });
    };
    // A constructor template hides one of the base's when they correspond (/11,
    // [basic.scope.scope]/4): equivalent template-heads, non-type parameters' types included, the
    // same associated constraints (type-constraints and requires-clauses, by the identity a
    // redeclaration is compared by), and the same parameter-type-list.
    const auto template_hidden_by = [&](const ClassRec* own_class, const ast::DeclSema& td) {
      const EntityRec& base_rec = w_->entities.rec(td.entity);
      return std::ranges::any_of(own_class->members, [&](const MemberDeclRec& own) {
        if (!own.is_ctor || !own.is_template) return false;
        const EntityRec& own_rec = w_->entities.rec(own.entity);
        if (own_rec.head != base_rec.head || own_rec.constraints != base_rec.constraints) return false;
        const auto own_template = q_->template_decl(own.entity);
        return own_template && equivalent_for_constraints(*own_template, td);
      });
    };
    const auto hidden = [&](const TypeRec& fr) {
      return std::ranges::any_of(at.hiding, [&](const ClassRec* own_class) { return hidden_by(own_class, fr); });
    };
    // [over.match.funcs.general]/9: for a single argument, not one whose first parameter is a
    // reference to cv P, where the declaring class is P or a base of P, and P is this class or a
    // base of it: the base's copy and move constructors, and a forwarding constructor template
    // deduced for this class.
    const auto excluded = [&](const TypeRec& fr) {
      if (args.size() != 1 || fr.params.empty() || !types().is_reference(fr.params[0])) return false;
      const QualType p = Types::unqualified(types().canonical(types().referee(fr.params[0])));
      if (!types().is_class(p)) return false;
      const EntityId pc = types().class_of(p);
      int paths = 0;
      const bool declaring_related = pc == base || base_path(pc, base, paths).has_value();
      paths = 0;
      return declaring_related && (pc == c || base_path(c, pc, paths).has_value());
    };
    for (const MemberDeclRec& m : br->members) {
      if (!m.is_ctor || (copy_init && m.is_explicit)) continue;
      if (m.is_template) {
        auto tmpl = q_->template_decl(m.entity);
        if (!tmpl || (copy_init && tmpl->explicit_condition == ConstId::none && tmpl->is_explicit)) continue;
        if (std::ranges::any_of(at.hiding, [&](const ClassRec* own_class) { return template_hidden_by(own_class, *tmpl); }))
          continue;
        const ast::DeclSema& td = patterns.emplace_back(*tmpl);
        Templates t = templates();
        auto targs = t.deduce_call(td, shapes, {}, m.defaults);
        if (!targs) continue;
        if (td.constraints != ConstId::none) {
          std::vector<ast::TemplateParamSema> ps = ins().seqs.elements(td.template_params);
          auto nf = t.substitute_for_satisfaction(td.constraints, Bindings::of(ps.empty() ? 0 : ps[0].depth, *targs));
          auto sat = nf ? q_->satisfied(*nf) : std::optional<bool>(false);
          if (sat && !*sat) continue;
        }
        auto st = t.specialization_type(td, *targs);
        if (!st) continue;
        const TypeRec sr = types().rec(*st);
        if (hidden(sr) || excluded(sr)) continue;
        Candidate k{EntityId::none, *st, true, m.is_deleted, &td, m.defaults, m.is_explicit || td.is_explicit};
        k.is_consteval = (td.flags & decl_flag::consteval_) != 0;
        if (td.explicit_condition != ConstId::none) {
          auto is_explicit = explicit_specialization(td, *targs);
          if (!is_explicit) continue;
          k.is_explicit = *is_explicit;
        }
        if (copy_init && (k.is_explicit || sr.params.empty() || k.required(sr.params.size()) > 1)) continue;
        if (sr.params.size() == 1 && Types::unqualified(types().canonical(sr.params[0])) == bt) continue;
        k.entity = specialization(td, *targs, *st);
        add_inherited(std::move(k), at);
      } else {
        const TypeRec fr = types().rec(m.type);
        if (hidden(fr) || excluded(fr)) continue;
        if (m.is_deleted && m.defaulted == CopyState::deleted) continue;
        Candidate k{m.entity, m.type, true, m.is_deleted, nullptr, m.defaults, m.is_explicit};
        k.is_consteval = m.is_consteval;
        k.constraints = m.constraints;
        const std::size_t required = k.required(fr.params.size());
        if (copy_init && (m.is_explicit || fr.params.empty() || required > 1)) continue;
        if (args.size() < required || (args.size() > fr.params.size() && !fr.variadic)) continue;
        if (m.ineligible || !trailing_constraints_satisfied(m.constraints)) continue;
        add_inherited(std::move(k), at);
      }
    }
  }
  QualType void_ = builtin(Builtin::void_);
  if (!user_copy) {
    QualType source = cr->defaulted_copy_const ? types().add_cv(ut, Cv::const_) : ut;
    QualType p = types().lvalue_ref(source);
    cands.push_back({cr->copy_ctor, types().function(void_, std::span(&p, 1), false, LangLinkage::cxx), true, cr->copy_deleted});
    // [class.copy.ctor]: a class whose implicit copy is deleted can still use a trivial
    // implicit move and transfer its representation. General implicit move is tracked in #244.
    if (cr->copy_deleted && cr->move_usable && !cr->move_nontrivial && !classes().declared_move(c, *cr) && args.size() == 1 &&
        args[0].cat() == ValueCategory::xvalue && same_unqualified(args[0].type(), ut) &&
        object_cv(args[0].type()) == Cv::none) {
      QualType move = types().rvalue_ref(ut);
      cands.push_back({EntityId::none, types().function(void_, std::span(&move, 1), false, LangLinkage::cxx), true, false});
    }
  }
  if (!cr->user_ctors && !copy_init) {
    // A dynamic class's implicit default constructor is a function of its own (#309).
    const EntityId implicit = cr->implicit_default_ctor;
    const QualType type = implicit == EntityId::none ? types().function(void_, {}, false, LangLinkage::cxx)
                                                     : w_->entities.rec(implicit).type;
    // An implicit default constructor can be deleted ([class.default.ctor]/2, [expr.prim.lambda.closure]/14).
    cands.push_back({implicit, type, true, cr->default_deleted});
  }
  if (polymorphic_base && list && std::ranges::any_of(cr->members, [&](const MemberDeclRec& member) {
        if (!member.is_ctor) return false;
        const auto params = types().rec(member.type).params;
        return !params.empty() && initializer_list_element(types().referee(params.front())) &&
               (params.size() == 1 || (member.defaults.size() > 1 && member.defaults[1] != NodeId::none));
      })) {
    // [over.match.list]: an empty list with a default constructor skips the first phase.
    const bool use_default = args.empty() && std::ranges::any_of(cands, [&](const Candidate& ctor) {
      return ctor.required(types().rec(ctor.type).params.size()) == 0;
    });
    if (!use_default) {
      diag(begin, Diag::base_initializer_list_constructor);
      return fail;
    }
  }
  // [over.best.ics]/4: list-initialization whose list has exactly one element, itself a list,
  // considers no user-defined conversion of it to the first parameter of a constructor of the
  // class when that parameter is the class or a reference to it: `X{{…}}` copies or moves an X
  // only when the inner list holds one.
  if (list && args.size() == 1 && is_braced(args[0])) {
    const Braced& inner = *braced_list(args[0]);
    std::vector<Candidate> kept;
    std::map<std::size_t, InheritedPaths> kept_paths;
    for (std::size_t i = 0; i < cands.size(); ++i) {
      const auto ps = types().rec(cands[i].type).params;
      if (!ps.empty()) {
        const QualType p = ps.front();
        const QualType target = Types::unqualified(types().canonical(types().is_reference(p) ? types().referee(p) : p));
        if (target == ut)
          if (auto ics = list_ics(inner, p); ics && ics->viable && ics->rank >= Ics::user_defined) continue;
      }
      if (const auto path = inherited.find(i); path != inherited.end()) kept_paths.emplace(kept.size(), path->second);
      kept.push_back(cands[i]);
    }
    cands = std::move(kept);
    inherited = std::move(kept_paths);
  }
  if (only.ctor != EntityId::none) {
    // An inheriting constructor's body calls the constructor selected where it was used.
    std::vector<Candidate> kept;
    std::map<std::size_t, InheritedPaths> kept_paths;
    for (std::size_t i = 0; i < cands.size(); ++i) {
      const auto path = inherited.find(i);
      if (cands[i].entity != (path != inherited.end() ? only.origin : only.ctor)) continue;
      if (path != inherited.end()) kept_paths.emplace(kept.size(), path->second);
      kept.push_back(cands[i]);
    }
    cands = std::move(kept);
    inherited = std::move(kept_paths);
  }
  const bool paren_aggregate = form == Construction::direct_paren_aggregate;
  const auto unresolved = diag_count();
  // Constructor arguments can convert through a user-defined conversion, a class's conversion
  // function included, in direct- and list-initialization ([over.match.ctor], [over.match.list],
  // [over.best.ics]/4). Copy-initialization's converting constructors cannot (/4.4); a nested list
  // is ranked by `list_ics`.
  constructor_argument_conversions_ = form != Construction::copy;
  // A braced-init-list argument (a list's nested one) is ranked by [over.ics.list].
  std::vector<const Braced*> lists;
  if (std::ranges::any_of(args, [&](const Ex& a) { return is_braced(a); }))
    for (const Ex& a : args) lists.push_back(braced_list(a));
  auto chosen = resolve(cands, args, begin, no_name(), std::nullopt, ut, lists, false, paren_aggregate);
  if (!chosen) {
    // The deleted implicit copy stands in for an implicit move that a volatile member's own move
    // constructor makes usable (#244).
    if (!user_copy && cr->copy_deleted && cr->move_usable && cr->move_nontrivial && !classes().declared_move(c, *cr) &&
        args.size() == 1 && args[0].cat() == ValueCategory::xvalue && same_unqualified(args[0].type(), ut) &&
        object_cv(args[0].type()) == Cv::none && classes().has_volatile_class_member(*cr) &&
        diag_count() == unresolved + 1 && diags_->back().id == diag_id(Diag::deleted_constructor)) {
      truncate_diags(unresolved);
      diag(begin, Diag::defaulted_copy_unsupported, ut);
      return fail;
    }
    if (chosen.error() == OverloadFailure::no_viable) return parenthesized_aggregate(t, args, begin, end);
    return fail;
  }
  const Candidate& k = cands[*chosen];
  // The state of the selected constructor when it is defaulted on its first declaration.
  const MemberDeclRec* selected_member = nullptr;
  if (k.entity != EntityId::none && !k.pattern)
    if (const auto m = std::ranges::find(cr->members, k.entity, &MemberDeclRec::entity); m != cr->members.end())
      selected_member = &*m;
  const CopyState defaulted = selected_member ? selected_member->defaulted : CopyState::ordinary;
  const bool defaulted_copy = defaulted != CopyState::ordinary && k.entity != cr->defaulted_default_ctor;
  const bool trivial_call = selected_member && selected_member->trivial_call;
  if (destination == ConstructorDestination::delegation) {
    if (k.entity == current_function) {
      diag(begin, Diag::delegating_constructor_cycle);
      return fail;
    }
  }
  if (form == Construction::copy_list && k.is_explicit) {
    diag(begin, Diag::copy_list_explicit_constructor, ut);
    return fail;
  }
  // An inherited constructor has its base constructor's access ([namespace.udecl]/19).
  const auto inherited_from = inherited.find(*chosen);
  const EntityId access_class = inherited_from != inherited.end() ? inherited_from->second.paths.front().back() : c;
  if (k.entity != EntityId::none && only.ctor == EntityId::none &&
      !check_access(access_class, k.pattern ? k.pattern->entity : k.entity, w_->entities.rec(access_class).name, begin))
    return fail;
  if (polymorphic_base || lambda_result) {
    // [class.base.init], [stmt.return]: the destructor is potentially invoked.
    if (!cr->destructor_usable) {
      diag(begin, polymorphic_base ? Diag::base_unusable_destructor : Diag::return_unusable_destructor, ut);
      return fail;
    }
    const EntityId destructor = cr->destructor_declaration();
    if (destructor != EntityId::none && !check_access(c, destructor, w_->entities.rec(destructor).name, begin)) return fail;
  }
  if (k.entity != EntityId::none && k.entity == cr->defaulted_default_ctor) {
    if (defaulted == CopyState::unsupported) {
      diag(begin, Diag::defaulted_default_constructor, ut);
      return fail;
    }
    if (form == Construction::default_init && Types::is_const(types().canonical(t)) && !const_default_constructible(t)) {
      diag(begin, Diag::defaulted_const_uninitialized, t);
      return fail;
    }
    // A potentially evaluated call needs the definition that uses the default member initializer
    // ([class.default.ctor], [class.base.init]/13). A type or exception-specification query does not.
    if (!unevaluated && compatibility() != ast::Compatibility::gcc) {
      for (const FieldRec& field : cr->fields) {
        if (!field.dmi || !types().is_reference(field.type)) continue;
        if (const auto init = q_->replay_default_member(*this, field.entity);
            init && (*init == NodeId::none || !check_binding_lifetime({*init, begin, end, {}}, false, begin)))
          return fail;
      }
    }
    if (defaulted == CopyState::trivial && !trivial_call) {
      ExprInfo info{ut, ValueCategory::prvalue, 0};
      // [dcl.init.general]: value-initialization zero-initializes before the trivial constructor.
      if (form == Construction::default_init) return node(ast::DefaultInit{info}, begin, end, info);
      return node(ast::ValueInit{info}, begin, end, info);
    }
  }
  // A specialization called is one whose definition the program requires ([temp.inst]/8).
  if (k.pattern) {
    const auto written_call = !unevaluated && end > begin
      ? std::optional(engine::DiagnosticRange{diagnostic_location(begin), end - begin}) : std::nullopt;
    demands.push_back({k.entity, ast::Loc{item_, loc_base_ + begin}, std::nullopt, written_call});
  }
  // The selected constructor's exception specification is needed ([except.spec]/13): a
  // templated one's deferred condition is evaluated for this specialization, and an invalid one
  // is an error here.
  if (k.entity != EntityId::none && !in_pattern()) {
    std::optional<ast::DeclSema> written = k.pattern ? std::optional(*k.pattern) : q_->written_member(k.entity);
    if (written && q_->deferred_exception(written->entity) &&
        !q_->replay_member_exception(*this, *written, k.entity, k.type))
      return fail;
  }
  TypeRec fr = types().rec(k.type);
  if (!require_concrete_parameters(fr, begin)) return fail;
  const bool implicit_copy = k.entity == EntityId::none && !fr.params.empty() && !types().rec(fr.params[0]).rvalue_ref;
  const CopyState copy = defaulted_copy ? defaulted : implicit_copy ? cr->defaulted_copy : CopyState::ordinary;
  // The implicit copy of an rvalue stands in for an implicit move that would call a subobject's
  // own move constructor (#244).
  const bool stands_for_move = (implicit_copy || (k.entity == cr->copy_ctor && !selected_member)) &&
      (cr->defaulted_copy != CopyState::ordinary ? classes().implicit_move_differs(c)
                                                 : classes().implicit_move_differs(c, /*defaulted=*/true)) &&
      args[0].cat() != ValueCategory::lvalue && object_cv(args[0].type()) == Cv::none;
  if (copy == CopyState::unsupported || stands_for_move) {
    diag(begin, Diag::defaulted_copy_unsupported, ut);
    return fail;
  }
  // The implicit copy or move from a nested braced-init-list: the list initializes a temporary
  // the parameter binds to ([dcl.init.list]/3.7), then the copy.
  if (!lists.empty() && lists[0] && !fr.params.empty() &&
      (k.entity == EntityId::none || (copy == CopyState::trivial && !trivial_call))) {
    Ex src = braced_parameter(fr.params[0], *lists[0]);
    if (!src.ok()) return fail;
    return convert_node(src, ast::ConversionKind::lvalue_to_rvalue, ut);
  }
  if (copy == CopyState::trivial && !trivial_call) {
    Ex src = bind_reference(args[0], fr.params[0], args[0].begin);
    return src.ok() ? convert_node(src, ast::ConversionKind::lvalue_to_rvalue, ut) : fail;
  }
  if (k.entity == EntityId::none) {
    // Trivial: a copy of the argument's object, or nothing to construct.
    if (fr.params.empty()) {
      if (polymorphic_base || (lambda_result && cr->fields.empty() && cr->bases.empty() && !cr->default_deleted)) {
        // Keep the semantic initializer without laying out the class. For lambda results,
        // this implicit form is bounded to roots without subobject initialization.
        ExprInfo info{ut, ValueCategory::prvalue, 0};
        return node(ast::ValueInit{info}, begin, end, info);
      }
      if (lambda_result) {
        diag(begin, Diag::virtual_layout, ut);
        return fail;
      }
      return value_init_aggregate(ut, begin, end);
    }
    if (polymorphic_base || lambda_result) {
      // An implicit polymorphic copy is nontrivial ([class.copy.ctor]).
      diag(begin, Diag::virtual_layout, ut);
      return fail;
    }
    Ex a = args[0];
    return a.glvalue() ? convert_node(a, ast::ConversionKind::lvalue_to_rvalue, ut) : a;
  }
  const auto supplied = args.size();
  for (std::size_t i = supplied; i < fr.params.size() && i < k.defaults.size() && k.defaults[i] != NodeId::none; ++i) {
    auto a = default_argument(k.defaults[i], end, DefaultArgumentOrigin::interned, k.entity, fr.params[i], begin,
                              std::nullopt, i);
    if (!a) return fail;
    args.push_back(*a);
  }
  if (args.size() < fr.params.size()) {
    if (q_->defaults_pending(k.entity, args.size())) diag(end, Diag::default_arg_not_yet_defined);
    else diag(end, Diag::too_few_arguments, u64(fr.params.size()), u64(args.size()));
    return fail;
  }
  std::vector<Child> cs;
  for (std::size_t i = 0; i < args.size(); ++i) {
    const Ex& arg = args[i];
    Ex a;
    if (i >= fr.params.size()) {
      if (braced_list(arg)) {
        diag(arg.begin, Diag::not_supported, lex::Tk::l_brace);  // [expr.call]/12: no list for an ellipsis
        return fail;
      }
      a = variadic_argument(arg);
    } else {
      const QualType p = fr.params[i];
      // A base list can bind a class glvalue to a class reference without reading its value.
      // The default arguments have already been checked at their declarations.
      const bool class_ref = polymorphic_base && arg.glvalue() && types().is_class(arg.type()) &&
                             types().is_reference(p) && types().is_class(types().referee(p));
      const bool narrow = list && (!polymorphic_base || (i < supplied && !class_ref));
      if (const Braced* nested = i < supplied ? braced_list(arg) : nullptr) a = braced_parameter(p, *nested);
      else a = narrow ? list_element(p, arg) : convert(arg, p, arg.begin);
    }
    if (!a.ok()) return fail;
    // A parameter of class type: a temporary the caller initializes and destroys ([expr.call]/7).
    if (i < fr.params.size() && types().is_class(fr.params[i]) && !a.glvalue())
      a = materialize(a, Types::unqualified(fr.params[i]), false, true);
    if (!a.ok()) return fail;
    cs.push_back({a.id, a.begin >= begin ? a.begin - begin : 0});
  }
  ExprInfo info{ut, ValueCategory::prvalue, 0};
  // [dcl.init.general]/9: value-initialization zero-initializes before a constructor that is
  // not user-provided.
  const bool not_user_provided = k.entity == cr->implicit_default_ctor || k.entity == cr->defaulted_default_ctor;
  const u32 zero_first = not_user_provided && form != Construction::default_init ? 1 : 0;
  EntityId callee = k.entity;
  if (const auto from = inherited.find(*chosen); from != inherited.end()) {
    // [class.inhctor.init]: this class's constructor that initializes the base from the
    // arguments and the rest of the object as its implicit default constructor would.
    callee = q_->inheriting_constructor(c, callee, from->second.paths, k.type);
    if (callee == EntityId::none) {
      diag(begin, Diag::not_supported, lex::Tk::kw_using);
      return fail;
    }
    // Defined as a defaulted default constructor is, apart from the base: deleted where that
    // definition would be ill-formed ([class.inhctor.init]/1, [class.default.ctor]/2).
    if (q_->inheriting_constructor_deleted(callee)) {
      diag(begin, Diag::deleted_constructor, ut);
      return fail;
    }
  }
  Ex construction = node(ast::CtorCall{info, callee, zero_first, b_->list(cs)}, begin, end, info);
  if (!k.is_consteval) return construction;
  consteval_.insert(std::to_underlying(k.entity));
  return immediate_invocation(construction);
}

auto Sema::check_destructor_access(QualType type, u32 at, Diag unusable, bool base_subobject) -> bool {
  type = types().innermost_array_element(type);
  if (!types().is_class(type) || types().is_dependent(type)) return true;
  const EntityId owner = types().class_of(type);
  const ClassRec* record = class_rec(owner);
  if (!record) return true;
  if (record->destructor_dependent && in_template_definition()) return true;
  if (!record->destructor_usable) {
    diag(at, unusable, type);
    return false;
  }
  const EntityId destructor = record->destructor_declaration();
  if (destructor == EntityId::none) return true;
  const NameId name = w_->entities.rec(destructor).name;
  if (defer_type_access && !accessible(owner, record->access_of(destructor))) {
    deferred_access_.push_back({owner, destructor, name, at, true});
    return true;
  }
  // [class.protected]: access through a derived context needs a derived object.
  if (!base_subobject && record->access_of(destructor) == ast::Access::protected_ &&
      !accessible(owner, ast::Access::private_)) {
    diag(at, Diag::protected_member, name, types().class_type(owner));
    return false;
  }
  return check_access(owner, destructor, name, at);
}

auto Sema::runtime_default_supported(Ex operand) -> Ex {
  const auto ordinary_result = [&](ExprInfo info) {
    return info.category != ValueCategory::prvalue || !types().is_class(info.type);
  };
  const auto supported_operation = [&](const ast::Red& node) {
    if (node.is<ast::Call>()) return ordinary_result(node.get<ast::Call>().info);
    if (node.is<ast::MemberCall>()) return ordinary_result(node.get<ast::MemberCall>().info);
    if (node.is<ast::ImplicitConversion>()) {
      const auto conversion = node.get<ast::ImplicitConversion>().conversion;
      return conversion != ast::ConversionKind::user_defined && conversion != ast::ConversionKind::array_copy;
    }
    return node.is<ast::Literal>() || node.is<ast::SourceLine>() || node.is<ast::SourceLocation>() ||
           node.is<ast::DefaultSourceContext>() ||
           node.is<ast::DeclRef>() || node.is<ast::LocalRef>() || node.is<ast::This>() ||
           node.is<ast::Paren>() || node.is<ast::Member>() || node.is<ast::Subscript>() ||
           node.is<ast::Unary>() || node.is<ast::Binary>() || node.is<ast::OrderedBinary>() ||
           node.is<ast::Assign>() || node.is<ast::Conditional>() || node.is<ast::DefaultArg>();
  };
  const auto root = b_->commit(ast::Child{operand.id, 0});
  bool supported = true;
  auto visit = [&](this const auto& self, const ast::Red& node) -> void {
    if (node.is<ast::ConstantProbe>()) return;
    if (!supported) return;
    supported = supported_operation(node);
    if (supported) node.for_each_child(self);
  };
  visit(ast::Red(ins().ast, root.id, operand.begin));
  if (!supported || !q_->exceptions_enabled()) return bool_literal(supported, operand.begin, operand.end);
  return unary_noexcept(operand, operand.begin, operand.end);
}

auto Sema::unary_noexcept(Ex operand, u32 begin, u32 end, bool result_destroyed) -> Ex {
  switch (operand_throwing(operand, result_destroyed)) {
    case Throwing::no: return bool_literal(true, begin, end);
    case Throwing::yes: return bool_literal(false, begin, end);
    case Throwing::dependent: return dependent_node({operand}, begin, end, builtin(Builtin::bool_));
    case Throwing::failed: return {NodeId::none, begin, end};
  }
  std::unreachable();
}

auto Sema::operand_throwing(Ex operand, bool result_destroyed) -> Throwing {
  if (!operand.ok()) return Throwing::failed;
  if (dependent(operand)) return Throwing::dependent;
  const auto before = diag_count();
  bool missing_destructor_exception = false;
  auto destructor_throwing = [&](QualType type, u32 at) {
    if (!types().is_class(type) || !require_complete(type, at) || !check_destructor_access(type, at)) return false;
    const EntityId owner = types().class_of(type);
    const ClassRec* record = class_rec(owner);
    if (record && !record->destructor_noexcept && record->declared_destructor != EntityId::none &&
        record->destructor == EntityId::none) {
      if (missing_destructor_exception) return false;
      const auto nonthrowing = q_->replay_destructor_exception(*this, owner, at);
      missing_destructor_exception = !nonthrowing;
      return nonthrowing && !*nonthrowing;
    }
    return record && !record->destructor_noexcept.value_or(record->destructor == EntityId::none);
  };
  bool result_throws = result_destroyed && !operand.glvalue() && destructor_throwing(operand.type(), operand.begin);

  auto discarded_temporary_throwing = [&](Child child, u32 offset) {
    const auto info = expression_info(child.id);
    return info.category == ValueCategory::prvalue && destructor_throwing(info.type, offset + child.at);
  };
  // A call of a function whose condition its specializations decide, or of a closure's function
  // call operator whose condition its template's instantiations decide, in a template's
  // definition, makes the result value-dependent ([temp.dep.constexpr]).
  bool value_dependent = false;
  auto function_throwing = [&](EntityId function) {
    if (const auto nonthrowing = q_->defaulted_nonthrowing(function)) return !*nonthrowing;
    if (dependent_noexcept_calls_.contains(std::to_underlying(function))) value_dependent = true;
    auto written = q_->written_member(function);
    if (!written) written = q_->class_friend(function);
    QualType type = written ? written->type : w_->entities.rec(function).type;
    // A specification that depends on the template's parameters, for this specialization.
    std::optional<ast::DeclSema> pattern = written;
    if (!pattern)
      if (const EntityId t = w_->entities.rec(function).templ; t != EntityId::none) pattern = q_->template_decl(t);
    if (pattern && in_pattern() && q_->deferred_exception(pattern->entity)) {
      value_dependent = true;
    } else if (pattern) {
      if (auto resolved = q_->replay_member_exception(*this, *pattern, function, type)) type = *resolved;
    }
    return !types().rec(type).fn_noexcept;
  };
  auto operation_throwing = [&](const ast::Red& node) {
    if (node.is<ast::Throw>()) return true;
    if (node.is<ast::Call>()) {
      const auto call = node.get<ast::Call>();
      if (call.function != EntityId::none) return function_throwing(call.function);
      QualType type = expression_info(call.callee.id).type;
      if (types().is_pointer(type)) type = types().pointee(type);
      return !types().rec(type).fn_noexcept;
    }
    if (node.is<ast::MemberCall>()) return function_throwing(node.get<ast::MemberCall>().function);
    if (node.is<ast::ImmediateVirtualCall>()) return function_throwing(node.get<ast::ImmediateVirtualCall>().function);
    if (node.is<ast::ExplicitDestroy>()) {
      const auto receiver = expression_info(node.get<ast::ExplicitDestroy>().object.id).type;
      return destructor_throwing(types().pointee(receiver), node.offset());
    }
    if (node.is<ast::VirtualMemberCall>()) {
      // An explicit virtual destructor call: the static type's destructor's specification, which
      // every overrider's matches or strengthens ([except.spec]/8).
      const auto call = node.get<ast::VirtualMemberCall>();
      const EntityId function = ins().seqs.at(call.selection, 0).function;
      if (function != EntityId::none && w_->entities.rec(function).kind == EntityKind::destructor)
        return destructor_throwing(types().pointee(expression_info(call.object.id).type), node.offset());
    }
    if (node.is<ast::AssignmentCall>()) return function_throwing(node.get<ast::AssignmentCall>().function);
    if (node.is<ast::CtorCall>()) return function_throwing(node.get<ast::CtorCall>().ctor);
    // [except.spec], [expr.new]: array allocation calls its operator new[], a child call the
    // visitor checks with the operands, or the usual global one where syntax-only analysis
    // selects it without naming it.
    if (node.is<ast::NewArray>() && node.get<ast::NewArray>().allocation.id == NodeId::none)
      return function_throwing(w_->allocation_function(AllocationFunction::allocate, /*array=*/true).entity);
    if (node.is<ast::VirtualDelete>()) return false;
    if (node.is<ast::DeleteObject>()) {
      // [expr.unary.noexcept]: the destructor is potentially invoked, then the deallocation.
      const auto d = node.get<ast::DeleteObject>();
      if (d.destructor != EntityId::none &&
          destructor_throwing(types().pointee(expression_info(d.address.id).type), node.offset()))
        return true;
      return function_throwing(d.function);
    }
    if (node.is<ast::DeleteArray>()) return function_throwing(node.get<ast::DeleteArray>().function);
    if (node.is<ast::ImplicitConversion>()) {
      const auto conversion = node.get<ast::ImplicitConversion>();
      if (conversion.conversion == ast::ConversionKind::user_defined) return function_throwing(conversion.function);
      if (conversion.conversion == ast::ConversionKind::to_void)
        return discarded_temporary_throwing(conversion.operand, node.offset());
    }
    if (node.is<ast::Materialize>()) return destructor_throwing(node.get<ast::Materialize>().info.type, node.offset());
    if (node.is<ast::OrderedBinary>()) {
      const auto binary = node.get<ast::OrderedBinary>();
      if (binary.op == ast::OrderedOp::comma) return discarded_temporary_throwing(binary.lhs, node.offset());
    }
    return false;
  };
  const auto root = b_->commit(ast::Child{operand.id, 0});
  auto visit = [&](this const auto& self, const ast::Red& node) -> void {
    result_throws |= operation_throwing(node);
    node.for_each_child(self);
  };
  visit(ast::Red(ins().ast, root.id, operand.begin));
  if (missing_destructor_exception || has_error_since(before)) return Throwing::failed;
  if (value_dependent) return Throwing::dependent;
  return result_throws ? Throwing::yes : Throwing::no;
}

auto Sema::bind_reference(Ex e, QualType r, u32 at_, bool extend, ReferenceInit init) -> Ex {
  if (!e.ok()) return e;
  if (dependent(e) || types().is_dependent(r)) {
    QualType t = types().referee(r);
    return dependent_node({e}, e.begin, e.end, types().is_dependent(t) ? std::nullopt : std::optional(t),
                          types().rec(r).rvalue_ref ? ValueCategory::xvalue : ValueCategory::lvalue);
  }
  e = overload_address(e, r, at_);
  if (!e.ok()) return e;
  if (is_bound_member(e) || types().is(e.type(), Builtin::overload_set)) return rvalue(e);
  TypeRec rr = types().rec(r);
  QualType t = rr.inner;
  Ex fail{NodeId::none, e.begin, e.end};
  if (e.glvalue() && e.info.bit_width) {
    diag(at_, Diag::bit_field_reference);
    return fail;
  }
  const bool direct_cat = direct_reference_category(e, rr);
  if (direct_cat && types().function_pointer_conversion(e.type(), t))
    return convert_node(e, ast::ConversionKind::qualification, t, e.cat());
  if (direct_cat && same_unqualified(e.type(), t)) {
    if (cv_within(object_cv(e.type()), object_cv(t))) {
      if (!check_enclosing_locals(e)) return fail;
      return extend ? extended(e) : e;
    }
    diag(at_, Diag::bind_drops_qualifiers, e.type(), r);
    return fail;
  }
  // [dcl.init.ref]/5.1, 5.3: qualification changes the type of the glvalue used to bind
  // the reference. An array prvalue still materializes its original array with the added top-level cv.
  if (!same_unqualified(e.type(), t) &&
      (direct_cat || (!e.glvalue() && (rr.rvalue_ref || object_cv(t) == Cv::const_))) &&
      array_reference_compatible(e.type(), t)) {
    if (!e.glvalue()) {
      e = materialize(e, types().add_cv(e.type(), object_cv(t)), extend);
      if (!e.ok()) return e;
    } else {
      if (!check_enclosing_locals(e)) return fail;
      if (extend) e = extended(e);
    }
    return convert_node(e, ast::ConversionKind::qualification, t, e.cat());
  }
  // [dcl.init.ref]/5.1, 5.3: to the base class subobject of a derived class's object, a prvalue
  // materialized first (and its lifetime extended with the reference's, [class.temporary]/6).
  if (types().is_class(e.type()) && types().is_class(t) && !same_unqualified(e.type(), t) &&
      (direct_cat || rr.rvalue_ref || object_cv(t) == Cv::const_) &&
      !(rr.rvalue_ref && e.cat() == ValueCategory::lvalue)) {
    int paths = 0;
    if (is_complete(e.type()) && base_path(types().class_of(e.type()), types().class_of(t), paths)) {
      if (!cv_within(object_cv(e.type()), object_cv(t))) {
        diag(at_, Diag::bind_drops_qualifiers, e.type(), r);
        return fail;
      }
      if (!e.glvalue())
        return to_base(materialize(e, types().add_cv(e.type(), object_cv(t)), extend), types().class_of(t), at_);
      if (!check_enclosing_locals(e)) return fail;
      const bool binding_lvalue_reference = !rr.rvalue_ref && e.cat() == ValueCategory::lvalue;
      Ex b = to_base(e, types().class_of(t), at_, binding_lvalue_reference);
      return b.ok() && extend ? extended(b) : b;
    }
  }
  if (init != ReferenceInit::conversion_result && types().is_class(e.type()) && !reference_related(t, e.type()))
    if (auto bound = bind_through_conversion(e, r, at_, extend, init == ReferenceInit::direct)) return *bound;
  bool const_ref = object_cv(t) == Cv::const_;
  if (!rr.rvalue_ref && !const_ref) {
    if (e.cat() == ValueCategory::lvalue && same_unqualified(e.type(), t)) diag(at_, Diag::bind_drops_qualifiers, e.type(), r);
    else diag(at_, Diag::bind_to_rvalue, t);
    return fail;
  }
  // [dcl.init.ref]/5.4.4: an rvalue reference does not bind to an lvalue of a reference-related
  // type. Of another type, the lvalue converts to a temporary first (/5.4.1, /5.4.2).
  if (rr.rvalue_ref && e.cat() == ValueCategory::lvalue && reference_related(t, e.type())) {
    diag(at_, Diag::bind_to_lvalue, t);
    return fail;
  }
  // [dcl.init.ref]/5.3 materializes a reference-compatible class or array prvalue.
  if (!e.glvalue() && (types().is_class(t) || types().is_array(t)) && same_unqualified(e.type(), t)) {
    if (!cv_within(object_cv(e.type()), object_cv(t))) {
      diag(at_, Diag::bind_drops_qualifiers, e.type(), r);
      return fail;
    }
    // The same-class conversion validates the result object and keeps the prvalue.
    if (types().is_class(t)) e = convert(e, Types::unqualified(t), at_);
    return materialize(e, t, extend);
  }
  if (rr.rvalue_ref && e.cat() == ValueCategory::xvalue && compatibility() != ast::Compatibility::clang &&
      types().is_pointer(e.type()) && types().is_pointer(t) && similar_types(e.type(), t) == true &&
      !qualification_convertible(types().pointer(e.type()), types().pointer(t))) {
    diag(at_, Diag::bind_drops_qualifiers, e.type(), r);
    return fail;
  }
  if (types().is_class(e.type()) || types().is_class(t)) {
    // [dcl.init.ref]/5.4.1 applies the copy-initialization rules to select the conversion.
    // Direct-initialize from its result without any further user-defined conversion.
    if (init == ReferenceInit::conversion_result || reference_related(t, e.type())) {
      diag(at_, Diag::no_conversion, e.type(), r);
      return fail;
    }
    Ex result = convert(e, Types::unqualified(t), at_, /*preserve_conversion_result=*/true);
    return bind_reference(result, r, at_, extend, ReferenceInit::conversion_result);
  }
  Ex v = convert(e, Types::unqualified(t), at_);
  if (!v.ok() || v.glvalue()) return v;
  return materialize(v, t, extend);
}

auto Sema::bind_through_conversion(Ex e, QualType r, u32 at_, bool extend, bool direct) -> std::optional<Ex> {
  const TypeRec rr = types().rec(r);
  const bool function = types().is_function(rr.inner);
  // An lvalue reference (or an rvalue reference to function) binds to an lvalue result first
  // (/5.1.2); an rvalue reference or a const lvalue reference to an rvalue one (/5.3.2), which
  // is materialized when it is a prvalue.
  std::optional<ConversionChoice> choice;
  if (!rr.rvalue_ref || function) choice = select_conversion(e, r, at_, direct, Yield::lvalue);
  if (!choice && !function && (rr.rvalue_ref || object_cv(rr.inner) == Cv::const_))
    choice = select_conversion(e, r, at_, direct, Yield::rvalue);
  if (!choice) return std::nullopt;
  Ex result = call_conversion(e, *choice, r, at_, /*preserve_result=*/true);
  return bind_reference(result, r, at_, extend, ReferenceInit::conversion_result);
}

auto Sema::reference_conversion_ics(const Ex& e, QualType r) -> std::optional<Ics> {
  const TypeRec rr = types().rec(r);
  const bool function = types().is_function(rr.inner);
  if (!rr.rvalue_ref || function)
    if (auto c = select_conversion(e, r, e.begin, false, Yield::lvalue)) return conversion_function_ics(*c);
  if (!function && (rr.rvalue_ref || object_cv(rr.inner) == Cv::const_))
    if (auto c = select_conversion(e, r, e.begin, false, Yield::rvalue)) return conversion_function_ics(*c);
  return std::nullopt;
}

auto Sema::extended(Ex e) -> Ex {
  if (auto m = as<ast::Materialize>(e)) {
    Ex op = extended_aggregate({m->operand.id, e.begin + m->operand.at, e.end, {}});
    return node(ast::Materialize{m->info, m->destructor, 1, at(op, e.begin)}, e.begin, e.end, m->info);
  }
  if (auto p = as<ast::Paren>(e)) {
    Ex inner = extended({p->operand.id, e.begin + p->operand.at, e.end, {}});
    return node(ast::Paren{p->info, at(inner, e.begin)}, e.begin, e.end, p->info);
  }
  // Through a base subobject or an identity-preserving glvalue cast ([class.temporary]/6).
  if (auto c = as<ast::ImplicitConversion>(e); c &&
      (c->conversion == ast::ConversionKind::derived_to_base || c->conversion == ast::ConversionKind::base_to_derived ||
       c->conversion == ast::ConversionKind::qualification ||
       (c->conversion == ast::ConversionKind::reinterpret && c->info.category != ValueCategory::prvalue))) {
    Ex inner = extended({c->operand.id, e.begin + c->operand.at, e.end, {}});
    return node(ast::ImplicitConversion{c->info, c->conversion, c->function, at(inner, e.begin)}, e.begin, e.end, c->info);
  }
  if (auto m = as<ast::Member>(e); m && !m->arrow && !m->reference) {
    Ex inner = extended({m->object.id, e.begin + m->object.at, e.end, {}});
    return node(ast::Member{m->info, m->member, m->field, 0, 0, at(inner, e.begin)}, e.begin, e.end, m->info);
  }
  if (auto m = as<ast::OrderedBinary>(e)) {
    if (m->op == ast::OrderedOp::dot_star) {
      Ex inner = extended({m->lhs.id, e.begin + m->lhs.at, e.end, {}});
      return node(ast::OrderedBinary{m->info, m->op, at(inner, e.begin), m->rhs}, e.begin, e.end, m->info);
    }
    if (m->op == ast::OrderedOp::comma) {
      Ex inner = extended({m->rhs.id, e.begin + m->rhs.at, e.end, {}});
      return node(ast::OrderedBinary{m->info, m->op, m->lhs, at(inner, e.begin)}, e.begin, e.end, m->info);
    }
  }
  if (auto c = as<ast::Conditional>(e); c && c->info.category != ValueCategory::prvalue) {
    Ex t = extended({c->then_.id, e.begin + c->then_.at, e.end, {}});
    Ex f = extended({c->else_.id, e.begin + c->else_.at, e.end, {}});
    return node(ast::Conditional{c->info, c->condition, at(t, e.begin), at(f, e.begin)}, e.begin, e.end, c->info);
  }
  if (auto s = as<ast::Subscript>(e)) {
    Ex base{s->base.id, e.begin + s->base.at, e.end, {}};
    if (auto c = as<ast::ImplicitConversion>(base); c && c->conversion == ast::ConversionKind::array_to_pointer) {
      Ex inner = extended({c->operand.id, base.begin + c->operand.at, e.end, {}});
      Ex new_base = node(ast::ImplicitConversion{c->info, c->conversion, c->function, at(inner, base.begin)}, base.begin,
                         base.end, c->info);
      return node(ast::Subscript{s->info, at(new_base, e.begin), s->index}, e.begin, e.end, s->info);
    }
  }
  return e;
}

auto Sema::extended_aggregate(Ex e) -> Ex {
  if (!e.ok()) return e;
  // A std::initializer_list's backing array lives as long as the list ([dcl.init.list]/6).
  if (auto list = initializer_list_backings_.find(std::to_underlying(e.id)); list != initializer_list_backings_.end()) {
    const InitializerListBacking parts = list->second;
    Ex r = initializer_list_object(parts, true);
    return r.ok() ? Ex{r.id, e.begin, e.end, r.info} : e;
  }
  if (auto p = as<ast::Paren>(e)) {
    Ex inner = extended_aggregate({p->operand.id, e.begin + p->operand.at, e.end, {}});
    if (inner.id == p->operand.id) return e;
    return node(ast::Paren{p->info, at(inner, e.begin)}, e.begin, e.end, p->info);
  }
  if (auto dmi = as<ast::DefaultMemberInit>(e)) {
    Ex inner = extended_aggregate({dmi->init.id, e.begin + dmi->init.at, e.end, dmi->info});
    if (inner.id == dmi->init.id) return e;
    return node(ast::DefaultMemberInit{dmi->info, at(inner, e.begin)}, e.begin, e.end, dmi->info);
  }
  if (auto c = as<ast::Conditional>(e); c && c->info.category == ValueCategory::prvalue) {
    Ex t = extended_aggregate({c->then_.id, e.begin + c->then_.at, e.end, {}});
    Ex f = extended_aggregate({c->else_.id, e.begin + c->else_.at, e.end, {}});
    if (t.id == c->then_.id && f.id == c->else_.id) return e;
    return node(ast::Conditional{c->info, c->condition, at(t, e.begin), at(f, e.begin)}, e.begin, e.end, c->info);
  }
  if (auto m = as<ast::OrderedBinary>(e); m && m->op == ast::OrderedOp::comma &&
      m->info.category == ValueCategory::prvalue) {
    Ex inner = extended_aggregate({m->rhs.id, e.begin + m->rhs.at, e.end, {}});
    if (inner.id == m->rhs.id) return e;
    return node(ast::OrderedBinary{m->info, m->op, m->lhs, at(inner, e.begin)}, e.begin, e.end, m->info);
  }
  if (auto l = as<ast::InitList>(e); l && !paren_aggregates_.contains(std::to_underlying(e.id))) {
    const std::span<const Ex> prev = list_elements(e);
    if (prev.empty()) return e;
    const std::vector<Element> elems = elements(l->info.type);
    if (elems.size() != prev.size()) return e;
    std::vector<Ex> out(prev.begin(), prev.end());
    bool changed = false;
    for (std::size_t i = 0; i < out.size(); ++i) {
      Ex next = types().is_reference(elems[i].type) ? extended(out[i]) : extended_aggregate(out[i]);
      if (next.id != out[i].id) {
        out[i] = next;
        changed = true;
      }
    }
    if (!changed) return e;
    return list_of(l->info.type, std::move(out), e.begin, e.end);
  }
  if (auto lam = as<ast::Lambda>(e)) {
    const std::span<const Ex> prev = list_elements(e);
    if (prev.empty()) return e;
    std::vector<Ex> out(prev.begin(), prev.end());
    std::vector<Child> cs;
    cs.reserve(out.size());
    bool changed = false;
    for (Ex& mi_ex : out) {
      if (auto mi = as<ast::MemberInit>(mi_ex)) {
        Ex init{mi->init.id, mi_ex.begin + mi->init.at, mi_ex.end, {}};
        Ex next = types().is_reference(mi->type) ? extended(init) : extended_aggregate(init);
        if (next.id != init.id) {
          mi_ex = node(ast::MemberInit{mi->field, mi->type, at(next, mi_ex.begin)}, mi_ex.begin, mi_ex.end);
          changed = true;
        }
      }
      cs.push_back(at(mi_ex, e.begin));
    }
    if (!changed) return e;
    Ex r = node(ast::Lambda{lam->info, lam->closure, b_->list(cs)}, e.begin, e.end, lam->info);
    list_elems_[std::to_underlying(r.id)] = std::move(out);
    return r;
  }
  return e;
}

auto Sema::capture_this_for_dependent_name(NameId name, u32 begin, u32 end) -> void {
  if (lambdas_.empty() || !this_type || lambdas_.back().static_ || unevaluated != 0) return;
  // Only when every enclosing lambda captures `this` already or may capture it implicitly.
  if (!std::ranges::all_of(lambdas_, [](const LambdaFrame& f) { return f.this_field || f.default_capture != 0; }))
    return;
  const auto before = diag_count();
  (void)name_expr(name, begin, end, /*callee=*/true);
  truncate_diags(before);
}

auto Sema::name_expr(NameId name, u32 begin, u32 end, bool callee, bool immediate_default_call) -> Ex {
  if (ins().names.spelling(name) == "__PRETTY_FUNCTION__" && in_function_or_lambda_body())
    return pretty_function(begin, end);
  auto pack_expr = [&]() -> std::optional<Ex> {
    bool is_pack = false;
    u32 ctx = 0;
    if (auto key = pack_element(name, is_pack, &ctx)) {
      if (ctx != lambdas_.size() || (*key & capture_bit)) return captured(ctx, *key, name, begin, end);
      ExprInfo info{types().referee(locals_[*key].type), ValueCategory::lvalue, 0};
      return node(ast::LocalRef{info, *key}, begin, end, info);
    }
    if (!is_pack) return std::nullopt;
    // An enclosing function's pack in an expansion that also expands a generic lambda's own pack:
    // the lambda's specializations expand it, over its captures of the elements.
    if (!pattern_packs_.empty() && std::ranges::any_of(std::span(lambdas_).subspan(std::min<std::size_t>(ctx, lambdas_.size())),
                                                       [](const LambdaFrame& f) { return !f.head.empty(); }))
      return dependent_node({}, begin, end);
    diag(begin, Diag::unexpanded_pack, name);
    return Ex{NodeId::none, begin, end};
  };
  // Block scopes, innermost first: a scope's locals and the names its using-declarations
  // brought in ([namespace.udecl]) hide those of enclosing scopes ([basic.scope.hiding]);
  // using-declarations of one scope make one set.
  const auto pack_scope = init_capture_pack_scope(name);
  for (std::size_t d = scopes_.size(); d-- > 0;) {
    for (auto p = scopes_[d].rbegin(); p != scopes_[d].rend(); ++p)
      if (p->first == name) {
        u32 ctx = context_of(d);
        if (!(p->second & capture_bit)) {
          const ast::LocalRec& local = ctx == lambdas_.size() ? locals_[p->second] : lambdas_[ctx].outer_locals[p->second];
          if (local.flags & local_flag::ambiguous_binding) {
            diag(begin, Diag::ambiguous_name, name);
            return {NodeId::none, begin, end};
          }
          if (!unevaluated && (local.flags & local_flag::default_argument_parameter)) {
            diag(begin, Diag::parameter_in_default_argument, name);
            return {NodeId::none, begin, end};
          }
        }
        // A local of an enclosing function, or an init-capture: through the lambdas' captures.
        if (ctx != lambdas_.size() || (p->second & capture_bit)) return captured(ctx, p->second, name, begin, end);
        const ast::LocalRec& l = locals_[p->second];
        // A variable whose type its own initializer deduces ([dcl.spec.auto.general]/11).
        if (types().has_placeholder(l.type)) {
          diag(begin, Diag::auto_used_in_initializer, name);
          return {NodeId::none, begin, end};
        }
        // A function parameter pack of the definition: its uses are expanded ([temp.variadic]).
        if (types().kind(l.type) == TypeKind::pack_expansion) {
          if (pattern_packs_.empty()) {
            diag(begin, Diag::unexpanded_pack, name);  // [temp.variadic]/5: outside every expansion
            return {NodeId::none, begin, end};
          }
          note_pack({0, 0, name});
          return dependent_node({}, begin, end);
        }
        return local_ref(p->second, begin, end);
      }
    if (pack_scope == d) return *pack_expr();
    if (std::ranges::any_of(block_types_, [&](const BlockType& t) { return t.depth == d && t.name == name && !t.is_tag; })) {
      diag(begin, Diag::type_as_expression, name);  // [expr.prim.id]: a type is not an expression
      return {NodeId::none, begin, end};
    }
    std::vector<ast::DeclSema> used;
    for (const BlockUsing& u : block_usings_)
      if (u.depth == d && u.name == name) used.insert(used.end(), u.decls.begin(), u.decls.end());
    if (!used.empty()) return decls_expr(std::move(used), true, name, begin, end, callee,
                                         ExprLookup::unqualified_namespace);
    // Enumerators a `using enum` brought into this block scope ([enum.udecl]) coexist with tags.
    for (auto u = using_enums_.rbegin(); u != using_enums_.rend(); ++u)
      if (u->first == d)
        if (auto r = find_enumerator(u->second, name, begin, end)) return *r;
    if (std::ranges::any_of(block_types_, [&](const BlockType& t) { return t.depth == d && t.name == name; })) {
      diag(begin, Diag::type_as_expression, name);  // [expr.prim.id]: a type is not an expression
      return {NodeId::none, begin, end};
    }
  }
  // A function parameter pack of an instantiation, unless a block declares the name: its element
  // ([temp.variadic]/8).
  if (auto pack = pack_expr()) return *pack;
  // A non-type template parameter is a prvalue whose value depends on the argument
  // ([temp.param]/8, [temp.dep.constexpr]). For a local class, its enclosing blocks sit inside the
  // template's scope and are checked before the template parameters.
  auto check_template_param = [&]() -> std::optional<Ex> {
    const ast::TemplateParamSema* p = template_param(name);
    if (!p) return std::nullopt;
    if (p->kind == ast::TemplateArgKind::type) {
      diag(begin, Diag::expected_expression);
      return Ex{NodeId::none, begin, end};
    }
    if (p->pack && pattern_packs_.empty() && frames_.empty()) {
      diag(begin, Diag::unexpanded_pack, name);  // [temp.variadic]/5: outside every expansion
      return Ex{NodeId::none, begin, end};
    }
    if (auto a = bound_arg(*p)) {
      if (types().is_reference(a->type) && ins().values.is<ast::VLvalue>(a->value)) {
        const auto target = ins().values.get<ast::VLvalue>(a->value);
        const auto entity = ins().values.get<ast::VEntity>(target.base).entity;
        ExprInfo info{types().referee(a->type), ValueCategory::lvalue, 0};
        Ex result = node(ast::DeclRef{info, entity}, begin, end, info);
        declared_types_[std::to_underlying(result.id)] = a->type;
        return result;
      }
      if (constraint_binding_notes && constraint_binding_notes->size() < 3 && !p->pack &&
          a->kind == ast::TemplateArgKind::value && ins().values.is<ast::VInt>(a->value) &&
          types().builtin_of(ins().values.get<ast::VInt>(a->value).type)) {
        const auto label = arg(name);
        const auto value = arg(a->value);
        if (std::ranges::none_of(*constraint_binding_notes, [&](const auto& note) {
              return note.args.front() == label && note.args.back() == value;
            }))
          constraint_binding_notes->push_back({{}, diag_id(Diag::constraint_integer_binding), {label, value}});
      }
      if (!ins().values.is<ast::VAggregate>(a->value))
        return literal(Types::unqualified(a->type), a->value, ValueCategory::prvalue, begin, end);
      QualType declared = types().canonical(Types::unqualified(a->type));
      QualType object_type = types().add_cv(declared, Cv::const_);
      EntityId object = w_->entities.entity({.kind = EntityKind::template_parameter_object,
                                             .name = no_name(), .type = object_type, .args = {*a}});
      if (!unevaluated) q_->use_template_parameter_object(object);
      ExprInfo info{object_type, ValueCategory::lvalue, 0};
      Ex result = node(ast::DeclRef{info, object}, begin, end, info);
      declared_types_[std::to_underlying(result.id)] = declared;
      return result;
    }
    ConstId v = ins().intern_value(ast::VDepParam{p->depth, p->index});
    QualType declared = Types::unqualified(p->type);
    const bool reference_parameter = types().is_reference(declared) || ast::lvalue_placeholder(p->placeholder);
    const bool class_parameter = types().is_class(declared) && !types().is_dependent(declared);
    QualType type = class_parameter ? types().add_cv(declared, Cv::const_) : types().referee(declared);
    ExprInfo info{type, class_parameter || reference_parameter ? ValueCategory::lvalue : ValueCategory::prvalue,
                  expr_flag::dependent};
    Ex result = node(ast::Literal{info, v}, begin, end, info);
    if (class_parameter || reference_parameter) declared_types_[std::to_underlying(result.id)] = declared;
    return result;
  };
  if (!outer())
    if (auto r = check_template_param()) return *r;
  if (const auto* declaration = earlier_nested_enumerator(name))
    return enumerator_in_list(*declaration, begin, end);
  // The enclosing class's members ([basic.scope.class]).
  if (current_class != EntityId::none) {
    // A name a using-declaration takes from a dependent base is type-dependent ([temp.dep.expr]/3).
    if (q_->dependent_member_using(current_class, name)) return dependent_node({}, begin, end);
    if (auto r = class_member(current_class, name, begin, end, begin, std::nullopt, /*unqualified=*/true)) return *r;
    if (!class_rec(current_class))
      if (auto r = incomplete_class_member(name, begin, end, begin, /*unqualified=*/true, callee)) return *r;
    // Then the classes it is nested in ([class.nest], [basic.lookup.unqual]/2).
    for (EntityId k = enclosing_class(current_class); k != EntityId::none; k = enclosing_class(k)) {
      if (q_->dependent_member_using(k, name)) return dependent_node({}, begin, end);
      if (class_rec(k)) {
        if (auto r = class_member(k, name, begin, end, begin, std::nullopt, /*unqualified=*/true)) return *r;
      } else if (auto r = enclosing_prefix_value(k, name, begin, end, begin, /*unqualified=*/true, callee)) {
        return *r;
      }
    }
  }
  if (auto r = outer_block_value(name, begin, end, callee)) return *r;
  if (outer())
    if (auto r = check_template_param()) return *r;
  if (namespace_lambda && namespace_lambda->name == name)
    return undeduced_namespace_lambda(name, begin, end);
  std::vector<ast::DeclSema> found;
  for (auto p = own.rbegin(); p != own.rend(); ++p)
    if (p->name == name) {
      if (p->enum_initializer != ConstId::none)
        return literal(p->sema.type, p->enum_initializer, ValueCategory::prvalue, begin, end);
      found.push_back(p->sema);
    }
  // An earlier declarator of the member's own declaration (`static constexpr int a = 1, b = a;`).
  if (found.size() == 1 && current_class != EntityId::none && found[0].kind == ast::DeclKind::variable &&
      found[0].storage == ast::Storage::static_)
    return static_member(current_class, found[0].entity, found[0].type, begin, end);
  bool any = !found.empty();
  if (found.empty()) {
    for (DeclId d : q_->visible_decls(name, directives(), immediate_default_call)) {
      any = true;
      ast::DeclSema s = q_->decl_sema(d);
      if (s.entity != EntityId::none && !is_special(s)) found.push_back(s);  // else its item diagnosed it
    }
    if (immediate_default_call && ambiguous_namespace_call(found, name, begin))
      return {NodeId::none, begin, end};
  }
  return decls_expr(std::move(found), any, name, begin, end, callee, ExprLookup::unqualified_namespace);
}

// GNU `__builtin_add_overflow`, `__builtin_sub_overflow` and `__builtin_mul_overflow`: the
// operands are of any integral type or unscoped enumeration, the result a pointer to a writable
// integer other than `bool`. The exact result is computed in a 128-bit type, unsigned when both
// operands are, which holds the exact sum, difference or product of two operands up to 64 bits;
// the call stores it converted and returns whether that changed its value.
auto Sema::builtin_overflow_call(ast::BuiltinOp op, std::span<const Ex> args, u32 begin, u32 end) -> Ex {
  const Ex invalid{NodeId::none, begin, end};
  if (!builtin_arity(3, args.size(), begin) ||
      std::ranges::any_of(args, [](const Ex& arg) { return !arg.ok(); }))
    return invalid;
  const QualType result = builtin(Builtin::bool_);
  if (any_dependent(args)) return dependent_node(args, begin, end, result);

  // The integral type an operand or result object is represented as, when it is up to 64 bits.
  const auto integral = [&](QualType type, bool enumeration) -> std::optional<Builtin> {
    type = types().canonical(Types::unqualified(type));
    if (enumeration && types().is_enum(type)) {
      const EntityId e = types().enum_of(type);
      const EnumRec* record = classes().find_enum(e);
      const auto underlying = enum_underlying(e);
      if (!record || record->scoped || !underlying) return std::nullopt;
      type = *underlying;
    }
    const auto kind = types().builtin_of(type);
    if (!kind || !ast::is_integral(*kind) || ast::width_of(w_->target, *kind) > 64) return std::nullopt;
    return kind;
  };
  bool both_unsigned = true;
  for (std::size_t i = 0; i < 2; ++i) {
    const auto kind = integral(args[i].type(), true);
    if (!kind) {
      diag(args[i].begin, Diag::builtin_overflow_operand, args[i].type());
      return invalid;
    }
    both_unsigned = both_unsigned && !ast::is_signed(w_->target, *kind);
  }
  const QualType output = types().canonical(args[2].type());
  const QualType destination =
      types().is_array(output) ? types().pointer(types().rec(output).inner) : Types::unqualified(output);
  const auto object = types().is_pointer(destination)
                          ? std::optional(types().canonical(types().pointee(destination))) : std::nullopt;
  const auto stored = object && !Types::is_const(*object) ? integral(*object, false) : std::nullopt;
  if (!stored || *stored == Builtin::bool_) {
    diag(args[2].begin, Diag::builtin_overflow_result, args[2].type());
    return invalid;
  }
  const QualType exact = builtin(both_unsigned ? Builtin::unsigned_int128 : Builtin::int128);
  const std::array params{exact, exact, destination};
  std::array<Child, 3> children;
  for (std::size_t i = 0; i < params.size(); ++i) {
    const Ex arg = convert(args[i], params[i], args[i].begin);
    if (!arg.ok()) return invalid;
    children[i] = at(arg, begin);
  }
  const ExprInfo info{result, ValueCategory::prvalue, 0};
  return node(ast::BuiltinCall{info, op, b_->list(children)}, begin, end, info);
}

auto Sema::constant_probe_safe(const ast::Red& expression, bool runtime_invariant) -> bool {
  if (expression.is<ast::Literal>() || expression.is<ast::ConstantProbe>()) return true;
  if (expression.is<ast::ValueInit>()) return types().is_scalar(expression.get<ast::ValueInit>().info.type);
  const auto known_scalar = [&](QualType t) {
    t = types().canonical(t);
    return Types::is_const(t) && !Types::is_volatile(t) &&
        (types().is_arithmetic(t) || types().is_enum(t) || types().is(t, Builtin::nullptr_t) ||
         (runtime_invariant && types().is_pointer(t)));
  };
  if (expression.is<ast::LocalRef>()) {
    const auto ref = expression.get<ast::LocalRef>();
    // Ordinary const locals can also have a speculative value recorded by the evaluator.
    // Pointer values in this table are from constant initialization, and nullptr_t has
    // only one value. Other local reads need not use their speculative value at runtime.
    if (runtime_invariant && !types().is(ref.info.type, Builtin::nullptr_t) &&
        !(types().is_pointer(ref.info.type) && !types().is_reference(locals_[ref.local].type))) return false;
    return known_scalar(ref.info.type) && local_values_[ref.local].has_value();
  }
  if (expression.is<ast::DeclRef>()) {
    const auto ref = expression.get<ast::DeclRef>();
    if (ref.entity == EntityId::none || ref.reference || !known_scalar(ref.info.type)) return false;
    const auto& entity = w_->entities.rec(ref.entity);
    return entity.templ == EntityId::none &&
        (entity.scope == EntityId::none || w_->entities.rec(entity.scope).kind == EntityKind::namespace_) &&
        (!runtime_invariant || q_->constant_value(ref.entity).has_value());
  }
  if (expression.is<ast::Unary>()) {
    using enum ast::UnaryOp;
    switch (expression.get<ast::Unary>().op) {
    case plus: case minus: case not_: case compl_: break;
    default: return false;
    }
  } else if (expression.is<ast::ImplicitConversion>()) {
    using enum ast::ConversionKind;
    switch (expression.get<ast::ImplicitConversion>().conversion) {
    case lvalue_to_rvalue: case integral: case floating: case floating_integral:
    case boolean: case null_pointer: case qualification: case array_to_pointer: break;
    case pointer:
      if (!runtime_invariant) return false;
      break;
    default: return false;
    }
  } else if (!expression.is<ast::Paren>() && !expression.is<ast::Binary>() &&
             !expression.is<ast::OrderedBinary>() && !expression.is<ast::Conditional>()) {
    return false;
  }
  bool safe = true;
  expression.for_each_child([&](const ast::Red& child) {
    safe = safe && constant_probe_safe(child, runtime_invariant);
  });
  return safe;
}

auto Sema::constant_probe_value(Ex operand, bool runtime_invariant) -> std::optional<ConstId> {
  if (!operand.ok()) return std::nullopt;
  // Loop controls can come from a statement tree that the parser already committed.
  const auto read = [&]<class T>() -> std::optional<T> {
    if (const auto published = b_->adopted_node(operand.id); published != NodeId::none) {
      if (ins().ast.is<T>(published)) return ins().ast.get<T>(published);
      return std::nullopt;
    }
    return as<T>(operand);
  };
  const auto child = [&](Child expr, ExprInfo info) {
    const auto id = b_->adopted_node(operand.id) == NodeId::none ? expr.id : b_->adopt(expr.id);
    return Ex{id, operand.begin + expr.at, operand.end, info};
  };
  while (const auto paren = read.operator()<ast::Paren>()) operand = child(paren->operand, paren->info);
  if (const auto lit = read.operator()<ast::Literal>()) return lit->value;
  if (!types().is_scalar(operand.type()) && !types().is_floating(operand.type())) return std::nullopt;
  const ExprInfo boolean{builtin(Builtin::bool_), ValueCategory::prvalue, 0};
  if (const auto logical = read.operator()<ast::OrderedBinary>();
      logical && (logical->op == ast::OrderedOp::logical_and || logical->op == ast::OrderedOp::logical_or)) {
    const auto lhs = constant_probe_value(child(logical->lhs, boolean), runtime_invariant);
    if (lhs && ins().values.is<ast::VInt>(*lhs)) {
      const bool truth = ins().values.get<ast::VInt>(*lhs).bits.lo != 0;
      return truth == (logical->op == ast::OrderedOp::logical_or)
          ? lhs : constant_probe_value(child(logical->rhs, boolean), runtime_invariant);
    }
    return std::nullopt;
  }
  if (const auto cond = read.operator()<ast::Conditional>()) {
    const auto choice = constant_probe_value(child(cond->condition, boolean), runtime_invariant);
    if (!choice || !ins().values.is<ast::VInt>(*choice)) return std::nullopt;
    return constant_probe_value(child(ins().values.get<ast::VInt>(*choice).bits.lo ? cond->then_ : cond->else_, cond->info),
                                runtime_invariant);
  }
  const auto root = b_->commit(ast::Child{operand.id, 0});
  if (!constant_of || !constant_probe_safe(ast::Red(ins().ast, root.id, operand.begin), runtime_invariant))
    return std::nullopt;
  const auto diagnostics = diag_count();
  auto value = constant_of(operand);
  if (diag_count() != diagnostics) {
    truncate_diags(diagnostics);
    return std::nullopt;
  }
  return value;
}

auto Sema::builtin_atomic_call(lex::AtomicBuiltin kind, std::vector<Ex>& args, u32 begin, u32 end,
                              bool rhs_before_address) -> Ex {
  using enum lex::AtomicBuiltin;
  using ir::MemOrder;
  using ir::Rmw;
  const Ex invalid{NodeId::none, begin, end};
  if (!w_->target.supports(ast::NativeOperation::gnu_atomic32)) {
    diag(begin, Diag::builtin_atomic_target);
    return invalid;
  }
  const bool cas = kind == compare_exchange;
  const bool any_fence = kind == fence || kind == signal_fence;
  const std::size_t arity = cas ? 6 : any_fence ? 1 : kind == load || kind == always_lock_free ? 2 : 3;
  if (!builtin_arity(arity, args.size(), begin) ||
      std::ranges::any_of(args, [](const Ex& arg) { return !arg.ok(); })) return invalid;

  const bool dependent_args = any_dependent(args);
  if (kind == always_lock_free)
    return dependent_args ? dependent_node(args, begin, end, builtin(Builtin::bool_))
                          : builtin_atomic_lock_free(args, begin, end);

  std::optional<QualType> result;
  if (cas) result = builtin(Builtin::bool_);
  else if (kind == store || any_fence) result = builtin(Builtin::void_);
  if (!any_fence && !dependent(args[0])) {
    args[0] = rvalue(args[0]);  // includes the ordinary array-to-pointer conversion
    if (!args[0].ok()) return invalid;
    if (!types().is_pointer(args[0].type())) {
      diag(args[0].begin, Diag::builtin_atomic_pointer);
      return invalid;
    }
  }
  if (dependent_args) {
    if (!result && types().is_pointer(args[0].type()))
      result = Types::unqualified(types().pointee(args[0].type()));
    return dependent_node(args, begin, end, result);
  }

  ast::AtomicOp operation = ast::AtomicOp::rmw;
  Rmw update = Rmw::xchg;
  bool returns_new = false;
  switch (kind) {
    case load: operation = ast::AtomicOp::load; break;
    case store: operation = ast::AtomicOp::store; break;
    case compare_exchange: operation = ast::AtomicOp::compare_exchange; break;
    case fence:
    case signal_fence: operation = ast::AtomicOp::fence; break;
    case exchange: break;
    case add_fetch: returns_new = true; [[fallthrough]];
    case fetch_add: update = Rmw::add; break;
    case sub_fetch: returns_new = true; [[fallthrough]];
    case fetch_sub: update = Rmw::sub; break;
    case and_fetch: returns_new = true; [[fallthrough]];
    case fetch_and: update = Rmw::and_; break;
    case or_fetch: returns_new = true; [[fallthrough]];
    case fetch_or: update = Rmw::or_; break;
    case xor_fetch: returns_new = true; [[fallthrough]];
    case fetch_xor: update = Rmw::xor_; break;
    case always_lock_free: std::unreachable();
  }

  if (!any_fence) {
    const QualType pointee = types().canonical(types().pointee(args[0].type()));
    const QualType element = Types::unqualified(pointee);
    // An integer, enumeration or pointer of a width the target accesses natively, naturally
    // aligned. A pointer's address arithmetic counts bytes, as `uintptr_t` would, and its
    // bitwise operations are refused as Clang refuses them (docs/compatibility.toml).
    const bool pointer = types().is_pointer(element);
    const bool enumeration = types().is_enum(element) && !deferred_enum_layout(element);
    const auto underlying = enumeration ? enum_underlying(types().enum_of(element)) : std::nullopt;
    const bool bool_enum = underlying && types().is(*underlying, Builtin::bool_);
    const bool boolean = bool_enum || types().is(element, Builtin::bool_);
    const bool unsupported_boolean = boolean && ((operation == ast::AtomicOp::rmw && update != Rmw::xchg) ||
                                                 (bool_enum && compatibility() == ast::Compatibility::clang));
    const bool scalar = types().is_integral(element) || enumeration || pointer;
    const auto size = scalar && !unsupported_boolean ? layout_of(element, false) : std::nullopt;
    if (!size || !w_->target.gnu_atomic_width(*size) || layout_of(element, true) != size) {
      diag(args[0].begin, Diag::builtin_atomic_pointer);
      return invalid;
    }
    if (pointer && operation == ast::AtomicOp::rmw && update != Rmw::xchg && update != Rmw::add &&
        update != Rmw::sub) {
      diag(args[0].begin, Diag::builtin_atomic_pointer_bitwise, element);
      return invalid;
    }
    if (kind != load && Types::is_const(pointee)) {
      diag(args[0].begin, Diag::builtin_atomic_const);
      return invalid;
    }
    if (!result) result = element;
    if (cas) {
      args[1] = rvalue(args[1]);
      if (!args[1].ok()) return invalid;
      if (!types().is_pointer(args[1].type()) ||
          !same_unqualified(types().pointee(args[1].type()), element) ||
          Types::cv(types().canonical(types().pointee(args[1].type()))) != Cv::none) {
        diag(args[1].begin, Diag::builtin_atomic_expected, element);
        return invalid;
      }
      args[3] = convert(args[3], builtin(Builtin::bool_), args[3].begin);
      if (!args[3].ok()) return invalid;
    }
    if (kind != load) {
      Ex& value = args[cas ? 2 : 1];
      const bool offset = pointer && operation == ast::AtomicOp::rmw && update != Rmw::xchg;
      value = convert(value, offset ? builtin(w_->target.ptrdiff_type) : element, value.begin);
      if (!value.ok()) return invalid;
    }
  }

  Ex& order_arg = args[cas ? 4 : arity - 1];
  std::optional<MemOrder> order;
  if (!builtin_atomic_order(order_arg, order)) return invalid;
  if (order && ((kind == load && !ir::atomic_load_order(*order)) ||
                (kind == store && !ir::atomic_store_order(*order)))) {
    diag(order_arg.begin, Diag::builtin_atomic_order);
    return invalid;
  }
  std::optional<MemOrder> failure;
  if (cas) {
    if (!builtin_atomic_order(args[5], failure)) return invalid;
    if (failure && (!ir::atomic_load_order(*failure) ||
                    (order && !ir::atomic_failure_order(*order, *failure)))) {
      diag(args[5].begin, Diag::builtin_atomic_failure_order);
      return invalid;
    }
    if (!failure || !order) order = failure = MemOrder::seq_cst;
  }
  // [atomics.fences]/7: a signal fence orders only against a signal handler on the same thread. It
  // is a compiler barrier: a relaxed fence keeps the order of memory accesses around it and emits
  // no instruction on either target. Its order argument is still checked and evaluated.
  if (kind == signal_fence) order = MemOrder::relaxed;
  std::vector<Child> children;
  children.reserve(arity);
  for (const Ex& arg : args) children.push_back(at(arg, begin));
  const ExprInfo info{*result, ValueCategory::prvalue, 0};
  return node(ast::AtomicCall{info, operation, std::to_underlying(order.value_or(MemOrder::seq_cst)),
                             std::to_underlying(failure.value_or(MemOrder::relaxed)), std::to_underlying(update),
                             returns_new, rhs_before_address, false, b_->list(children)}, begin, end, info);
}

auto Sema::openmp_flush(ir::MemOrder order, u32 begin, u32 end) -> Ex {
  const auto integer = builtin(Builtin::int_);
  const auto ordering = literal(integer, w_->values.integer(integer, std::to_underlying(order)),
                                ValueCategory::prvalue, begin, begin);
  std::vector<Ex> args{ordering};
  const auto fence = builtin_atomic_call(lex::AtomicBuiltin::fence, args, begin, end);
  return node(ast::ExprStmt{at(fence, begin)}, begin, end);
}

auto Sema::openmp_atomic(Ex body, bool read, ir::MemOrder order, u32 begin) -> Ex {
  using ir::MemOrder;
  if (order == MemOrder::acq_rel && compatibility() != ast::Compatibility::clang)
    order = read ? MemOrder::acquire : MemOrder::release;
  if (read ? !ir::atomic_load_order(order) : !ir::atomic_store_order(order)) {
    diag(begin, Diag::openmp_atomic_order);
    return body;
  }

  const auto bad_assignment = [&] {
    diag(begin, Diag::openmp_atomic_assignment);
    return body;
  };
  const auto unparenthesized = [&](Ex expression) {
    while (const auto paren = as<ast::Paren>(expression)) expression = conversion_operand(expression, paren->operand);
    return expression;
  };
  const auto expression = as<ast::ExprStmt>(body);
  if (!expression || expression->expr.id == NodeId::none) return bad_assignment();
  const auto assignment_expr = unparenthesized(conversion_operand(body, expression->expr));
  const auto assignment = as<ast::Assign>(assignment_expr);
  if (!assignment || assignment->op != ast::AssignOp::assign) return bad_assignment();

  const auto destination = conversion_operand(assignment_expr, assignment->lhs);
  const auto value = conversion_operand(assignment_expr, assignment->rhs);
  auto object = destination;
  if (read) {
    object = value;
    while (const auto conversion = as<ast::ImplicitConversion>(object))
      object = conversion_operand(object, conversion->operand);
    object = unparenthesized(object);
  }
  if (!object.glvalue() || !types().is_integral(types().canonical(object.type()))) return bad_assignment();
  const auto address = builtin_address_of(object, object.begin, object.end, object.begin);
  const auto integer = builtin(Builtin::int_);
  const auto call_begin = read ? value.begin : begin;
  const auto call_end = read ? value.end : body.end;
  const auto ordering = literal(integer, w_->values.integer(integer, std::to_underlying(order)),
                                ValueCategory::prvalue, call_begin, call_begin);
  std::vector<Ex> args{address};
  if (!read) args.push_back(value);
  args.push_back(ordering);
  auto result = builtin_atomic_call(read ? lex::AtomicBuiltin::load : lex::AtomicBuiltin::store,
                                   args, call_begin, call_end);
  if (read && result.ok()) result = assign(AsgOp::assign, destination, result, assignment_expr.begin);
  return node(ast::ExprStmt{at(result, begin)}, begin, body.end);
}

auto Sema::openmp_atomic_update(Ex body, ir::MemOrder order, bool explicit_order, u32 begin) -> Ex {
  using enum lex::AtomicBuiltin;
  if (explicit_order && compatibility() == ast::Compatibility::clang &&
      (order == ir::MemOrder::acquire || order == ir::MemOrder::acq_rel)) {
    diag(begin, Diag::openmp_atomic_order);
    return body;
  }
  const auto bad_update = [&] {
    diag(begin, Diag::openmp_atomic_update);
    return body;
  };
  const auto statement = as<ast::ExprStmt>(body);
  if (!statement || statement->expr.id == NodeId::none) return bad_update();
  auto expression = conversion_operand(body, statement->expr);
  while (const auto paren = as<ast::Paren>(expression)) expression = conversion_operand(expression, paren->operand);

  const auto unwrapped = [&](Ex input) {
    for (;;) {
      if (const auto paren = as<ast::Paren>(input))
        input = conversion_operand(input, paren->operand);
      else if (const auto conversion = as<ast::ImplicitConversion>(input))
        input = conversion_operand(input, conversion->operand);
      else return input;
    }
  };
  lex::AtomicBuiltin operation;
  Ex object;
  Ex operand;
  QualType computation{};
  bool reverse = false;
  const auto integer = builtin(Builtin::int_);
  if (const auto unary = as<ast::Unary>(expression)) {
    switch (unary->op) {
      case ast::UnaryOp::pre_inc:
      case ast::UnaryOp::post_inc: operation = fetch_add; break;
      case ast::UnaryOp::pre_dec:
      case ast::UnaryOp::post_dec: operation = fetch_sub; break;
      default: return bad_update();
    }
    object = conversion_operand(expression, unary->operand);
    operand = literal(integer, w_->values.integer(integer, 1), ValueCategory::prvalue, begin, begin);
    computation = object.type();
  } else if (const auto assignment = as<ast::Assign>(expression)) {
    object = conversion_operand(expression, assignment->lhs);
    operand = conversion_operand(expression, assignment->rhs);
    computation = assignment->computation;
    switch (assignment->op) {
      case ast::AssignOp::assign: {
        const auto arithmetic = unwrapped(operand);
        const auto binary = as<ast::Binary>(arithmetic);
        if (!binary || (binary->op != ast::BinaryOp::add && binary->op != ast::BinaryOp::sub)) return bad_update();
        const auto left = conversion_operand(arithmetic, binary->lhs);
        const auto right = conversion_operand(arithmetic, binary->rhs);
        const auto locator = [&](Ex candidate) {
          return b_->commit(ast::Child{unwrapped(candidate).id, 0}).id;
        };
        const auto destination = locator(object);
        const bool left_is_object = locator(left) == destination;
        const bool right_is_object = locator(right) == destination;
        if (left_is_object == right_is_object) return bad_update();
        operation = binary->op == ast::BinaryOp::add ? fetch_add : fetch_sub;
        computation = arithmetic.type();
        reverse = right_is_object;
        operand = reverse ? left : right;
        break;
      }
      case ast::AssignOp::add: operation = fetch_add; break;
      case ast::AssignOp::sub: operation = fetch_sub; break;
      case ast::AssignOp::bit_and: operation = fetch_and; break;
      case ast::AssignOp::bit_or: operation = fetch_or; break;
      case ast::AssignOp::bit_xor: operation = fetch_xor; break;
      default: return bad_update();
    }
  } else {
    return bad_update();
  }

  const auto type = types().canonical(object.type());
  const auto arithmetic = types().canonical(computation);
  if (!object.glvalue()) return bad_update();
  if (types().is(type, Builtin::float_) || types().is(type, Builtin::double_)) {
    const auto size = layout_of(type, false);
    if (!size || !w_->target.gnu_atomic_width(*size) || layout_of(type, true) != size ||
        (!types().is(arithmetic, Builtin::float_) && !types().is(arithmetic, Builtin::double_)) ||
        (operation != fetch_add && operation != fetch_sub)) return bad_update();
    const auto address = builtin_address_of(object, object.begin, object.end, object.begin);
    const auto value = convert(operand, Types::unqualified(arithmetic), operand.begin);
    if (!address.ok() || !value.ok()) return body;
    const auto update = operation == fetch_add ? ir::Rmw::add : ir::Rmw::sub;
    const ExprInfo info{builtin(Builtin::void_), ValueCategory::prvalue, 0};
    const auto result = node(ast::AtomicCall{info, ast::AtomicOp::floating_update, std::to_underlying(order),
                                            std::to_underlying(ir::MemOrder::relaxed), std::to_underlying(update),
                                            false, true, reverse, b_->list({at(address, begin), at(value, begin)})},
                             begin, body.end, info);
    return node(ast::ExprStmt{at(result, begin)}, begin, body.end);
  }
  if (!types().is_integral(type) || types().is(type, Builtin::bool_) || !types().is_integral(arithmetic) ||
      (reverse && operation == fetch_sub)) return bad_update();
  const auto address = builtin_address_of(object, object.begin, object.end, object.begin);
  if (!address.ok()) return body;
  const auto ordering = literal(integer, w_->values.integer(integer, std::to_underlying(order)),
                                ValueCategory::prvalue, begin, begin);
  std::vector<Ex> args{address, operand, ordering};
  const auto result = builtin_atomic_call(operation, args, begin, body.end, /*rhs_before_address=*/true);
  return node(ast::ExprStmt{at(result, begin)}, begin, body.end);
}

auto Sema::openmp_atomic_compare(Ex body, ir::MemOrder order, std::optional<ir::MemOrder> failure_order, u32 begin) -> Ex {
  const auto invalid = [&] {
    diag(begin, Diag::openmp_atomic_compare_form);
    return body;
  };
  const auto unwrapped = [&](Ex expression) {
    for (;;) {
      if (const auto paren = as<ast::Paren>(expression)) expression = conversion_operand(expression, paren->operand);
      else if (const auto conversion = as<ast::ImplicitConversion>(expression))
        expression = conversion_operand(expression, conversion->operand);
      else return expression;
    }
  };
  const auto single_statement = [&](Ex statement) {
    while (const auto compound = as<ast::Compound>(statement)) {
      const auto statements = b_->children(compound->stmts);
      if (statements.size() != 1) return Ex{NodeId::none, statement.begin, statement.end};
      statement = conversion_operand(statement, statements.front());
    }
    return statement;
  };
  Ex condition{NodeId::none, begin, begin};
  auto statement = single_statement(body);
  if (const auto selection = as<ast::If>(statement)) {
    if (selection->init.id != NodeId::none || selection->else_.id != NodeId::none) return invalid();
    condition = conversion_operand(statement, selection->condition);
    const auto then_statement = conversion_operand(statement, selection->then_);
    if (compatibility() == ast::Compatibility::gcc && !as<ast::Compound>(then_statement)) {
      diag(begin, Diag::openmp_atomic_compare_braces);
      return body;
    }
    statement = single_statement(then_statement);
  }
  const auto expression_stmt = as<ast::ExprStmt>(statement);
  if (!expression_stmt || expression_stmt->expr.id == NodeId::none) return invalid();
  const auto expression = unwrapped(conversion_operand(statement, expression_stmt->expr));
  const auto assignment = as<ast::Assign>(expression);
  if (!assignment || assignment->op != ast::AssignOp::assign) return invalid();
  const auto object = conversion_operand(expression, assignment->lhs);
  auto candidate = conversion_operand(expression, assignment->rhs);
  const auto locator = [&](Ex value) { return b_->commit(ast::Child{unwrapped(value).id, 0}).id; };
  const auto destination = locator(object);
  if (!condition.ok()) {
    const auto selection_expr = unwrapped(candidate);
    const auto selection = as<ast::Conditional>(selection_expr);
    if (!selection || locator(conversion_operand(selection_expr, selection->else_)) != destination) return invalid();
    condition = conversion_operand(selection_expr, selection->condition);
    candidate = conversion_operand(selection_expr, selection->then_);
  }
  condition = unwrapped(condition);
  const auto comparison = as<ast::Binary>(condition);
  if (!comparison) return invalid();
  const auto left_value = conversion_operand(condition, comparison->lhs);
  const auto right_value = conversion_operand(condition, comparison->rhs);
  const auto left = locator(left_value);
  const auto right = locator(right_value);
  const auto integer = builtin(Builtin::int_);
  const bool equality = comparison->op == ast::BinaryOp::eq;
  auto update = ir::Rmw::xchg;
  if (equality) {
    if (left != destination || right == destination || !as<ast::Literal>(unwrapped(candidate)) ||
        types().canonical(Types::unqualified(right_value.type())) != integer) return invalid();
  } else {
    if ((comparison->op != ast::BinaryOp::lt && comparison->op != ast::BinaryOp::gt) ||
        (left == destination) == (right == destination) ||
        locator(candidate) != (left == destination ? right : left)) return invalid();
    const bool maximum = (comparison->op == ast::BinaryOp::lt) == (left == destination);
    update = maximum ? ir::Rmw::max : ir::Rmw::min;
  }

  const auto type = types().canonical(object.type());
  if (!object.glvalue() || Types::is_const(type) || Types::unqualified(type) != integer ||
      types().canonical(Types::unqualified(candidate.type())) != integer ||
      layout_of(type, false) != layout_of(type, true)) return invalid();
  const auto address = builtin_address_of(object, object.begin, object.end, object.begin);
  const auto value = convert(candidate, integer, candidate.begin);
  if (!address.ok() || !value.ok()) return body;
  std::vector<Child> args{at(address, begin), at(value, begin)};
  if (equality) {
    const auto expected = convert(right_value, integer, right_value.begin);
    if (!expected.ok()) return body;
    args.push_back(at(expected, begin));
  }
  using ir::MemOrder;
  const auto failure = failure_order.value_or(order == MemOrder::release ? MemOrder::relaxed
                                              : order == MemOrder::acq_rel ? MemOrder::acquire : order);
  const ExprInfo info{builtin(Builtin::void_), ValueCategory::prvalue, 0};
  const auto result = node(ast::AtomicCall{info, ast::AtomicOp::integer_conditional_update, std::to_underlying(order),
                                          std::to_underlying(failure), std::to_underlying(update),
                                          false, true, false, b_->list(args)},
                           begin, body.end, info);
  return node(ast::ExprStmt{at(result, begin)}, begin, body.end);
}

auto Sema::builtin_call(const lex::BuiltinFunctionInfo& b, std::vector<Ex> args, u32 begin, u32 end, u32 paren_at) -> Ex {
  using enum lex::BuiltinFunction;
  if (b.function == atomic) return builtin_atomic_call(b.atomic_op, args, begin, end);
  if (b.function == source_location) {
    if (!builtin_arity(0, args.size(), begin)) return {NodeId::none, begin, end};
    return builtin_source_location(begin, end, q_->compatibility() == ast::Compatibility::gcc ? paren_at : begin);
  }
  if (b.function == source_line) {
    if (!builtin_arity(0, args.size(), begin)) return {NodeId::none, begin, end};
    const bool gcc = q_->compatibility() == ast::Compatibility::gcc;
    const QualType type = builtin(gcc ? Builtin::int_ : Builtin::unsigned_int);
    const u32 line = source_line_at(gcc ? paren_at : begin);
    if (default_source_observer_) {
      // Constant probes retain unevaluated operands for proof, but the default's invocation
      // line is still unknown. Only an evaluated use binds the enclosing default to a line.
      if (!unevaluated) default_source_observer_->line = true;
      const ExprInfo info{type, ValueCategory::prvalue, 0};
      return node(ast::SourceLine{info, line}, begin, end, info);
    }
    return literal(type, w_->values.integer(type, line), ValueCategory::prvalue, begin, end);
  }
  if (b.function == trap || b.function == unreachable) {
    // [utility.unreachable]: both are `void` and end the path they are on.
    if (!builtin_arity(0, args.size(), begin)) return {NodeId::none, begin, end};
    ExprInfo info{builtin(Builtin::void_), ValueCategory::prvalue, 0};
    const auto op = b.function == trap ? ast::BuiltinOp::trap : ast::BuiltinOp::unreachable;
    return node(ast::BuiltinCall{info, op, b_->list({})}, begin, end, info);
  }
  if (b.function == addressof) {
    if (!builtin_arity(1, args.size(), begin)) return {NodeId::none, begin, end};
    return builtin_addressof(args.front(), begin, end);
  }
  if (b.function == launder) {
    const Ex invalid{NodeId::none, begin, end};
    if (!builtin_arity(1, args.size(), begin) || !args.front().ok()) return invalid;
    const Ex operand = rvalue(args.front());
    if (!operand.ok()) return invalid;
    const auto type = Types::unqualified(types().canonical(operand.type()));
    if (dependent(operand))
      return dependent_node(args, begin, end, types().is_pointer(type) ? type : builtin(Builtin::dependent));
    if (!types().is_pointer(type)) {
      diag(operand.begin, Diag::builtin_launder_operand, operand.type());
      return invalid;
    }
    const auto pointee = types().rec(type).inner;
    if (types().is_void(pointee) || types().is_function(pointee)) {
      diag(operand.begin, Diag::builtin_launder_operand, operand.type());
      return invalid;
    }
    if (compatibility() == ast::Compatibility::clang && !require_complete(pointee, operand.begin)) return invalid;
    // Native pointer values carry their address and type without assumptions about the old object.
    return paren(operand, begin, end);
  }
  if (b.function == return_address || b.function == frame_address) return builtin_frame_query(b, args, begin, end);
  if (b.function == strlen) {
    if (!builtin_arity(1, args.size(), begin)) return {NodeId::none, begin, end};
    QualType param = types().pointer(types().add_cv(builtin(Builtin::char_), Cv::const_));
    return builtin_value_call(ast::BuiltinOp::strlen, builtin(w_->target.size_type), param, args.front(), begin, end);
  }
  if (b.function == ctz || b.function == ctzl || b.function == ctzll ||
      b.function == clz || b.function == clzl || b.function == clzll ||
      b.function == popcount || b.function == popcountl || b.function == popcountll) {
    if (!builtin_arity(1, args.size(), begin) || !args.front().ok()) return {NodeId::none, begin, end};
    const Builtin param_kind =
        (b.function == ctzll || b.function == clzll || b.function == popcountll) ? Builtin::unsigned_long_long
        : (b.function == ctzl || b.function == clzl || b.function == popcountl)  ? Builtin::unsigned_long
                                                                                 : Builtin::unsigned_int;
    const QualType param = builtin(param_kind);
    const auto op = (b.function == popcount || b.function == popcountl || b.function == popcountll)
                        ? ast::BuiltinOp::popcountg
                    : b.function == clz   ? ast::BuiltinOp::clz
                    : b.function == clzll ? ast::BuiltinOp::clzll
                    : b.function == clzl  ? (w_->target[Builtin::unsigned_long].size == 8 ? ast::BuiltinOp::clzll
                                                                                          : ast::BuiltinOp::clz)
                                          : ast::BuiltinOp::ctz_gcc_zero;
    Ex operand = args.front();
    if (!dependent(operand) && types().is_class(operand.type()))
      operand = exact_conversion_call(operand, param, operand.begin, /*allow_explicit=*/false).value_or(operand);
    return builtin_value_call(op, builtin(Builtin::int_), param, operand, begin, end);
  }
  if (b.function == bswap16 || b.function == bswap32 || b.function == bswap64) {
    if (!builtin_arity(1, args.size(), begin) || !args.front().ok()) return {NodeId::none, begin, end};
    const std::size_t width_idx = b.function == bswap16 ? 1 : b.function == bswap32 ? 2 : 3;
    const Builtin unsigned_kind = [&] {
      switch (w_->target.exact_width_int_types[width_idx]) {
        case Builtin::signed_char: return Builtin::unsigned_char;
        case Builtin::short_: return Builtin::unsigned_short;
        case Builtin::int_: return Builtin::unsigned_int;
        case Builtin::long_: return Builtin::unsigned_long;
        case Builtin::long_long: return Builtin::unsigned_long_long;
        default: return Builtin::unsigned_int;
      }
    }();
    const QualType ty = builtin(unsigned_kind);
    const auto op = b.function == bswap16 ? ast::BuiltinOp::bswap16
                  : b.function == bswap32 ? ast::BuiltinOp::bswap32
                                          : ast::BuiltinOp::bswap64;
    Ex operand = args.front();
    if (!dependent(operand) && types().is_class(operand.type()))
      operand = exact_conversion_call(operand, ty, operand.begin, /*allow_explicit=*/false).value_or(operand);
    return builtin_value_call(op, ty, ty, operand, begin, end);
  }
  if (b.function == wasm_memory_size || b.function == wasm_memory_grow) {
    const Ex invalid{NodeId::none, begin, end};
    const bool grow = b.function == wasm_memory_grow;
    if (!builtin_arity(grow ? 2 : 1, args.size(), begin)) return invalid;
    if (std::ranges::any_of(args, [](const Ex& a) { return !a.ok(); })) return invalid;
    const QualType size_ty = builtin(w_->target.size_type);
    if (any_dependent(args)) return dependent_node(args, begin, end, size_ty);
    const Ex mem_idx = convert(args[0], builtin(Builtin::int_), args[0].begin);
    if (!mem_idx.ok()) return invalid;
    std::vector<Child> children{at(mem_idx, begin)};
    if (grow) {
      const Ex delta = convert(args[1], size_ty, args[1].begin);
      if (!delta.ok()) return invalid;
      children.push_back(at(delta, begin));
    }
    const ExprInfo info{size_ty, ValueCategory::prvalue, 0};
    const auto op = grow ? ast::BuiltinOp::wasm_memory_grow : ast::BuiltinOp::wasm_memory_size;
    return node(ast::BuiltinCall{info, op, b_->list(children)}, begin, end, info);
  }
  if (b.function == complex) {
    const Ex invalid{NodeId::none, begin, end};
    if (!builtin_arity(2, args.size(), begin)) return invalid;
    if (std::ranges::any_of(args, [](const Ex& a) { return !a.ok(); })) return invalid;
    if (any_dependent(args)) return dependent_node(args, begin, end, builtin(Builtin::dependent));
    const Ex r0 = rvalue(args[0]), r1 = rvalue(args[1]);
    if (!r0.ok() || !r1.ok()) return invalid;
    const QualType t0 = Types::unqualified(types().canonical(r0.type()));
    const QualType t1 = Types::unqualified(types().canonical(r1.type()));
    if (!types().is_value_floating(t0) || t0 != t1) {
      diag(r0.begin, Diag::invalid_operands, r0.type(), r1.type());
      return invalid;
    }
    const QualType cty = types().complex(t0);
    const ExprInfo info{cty, ValueCategory::prvalue, 0};
    return node(ast::BuiltinCall{info, ast::BuiltinOp::complex, b_->list({at(r0, begin), at(r1, begin)})}, begin, end, info);
  }
  if (b.function == fp_isnan || b.function == fp_issignaling || b.function == fp_signbit) {
    // Type-generic: the operand keeps its own floating type, without promotion.
    const Ex invalid{NodeId::none, begin, end};
    if (!builtin_arity(1, args.size(), begin) || !args.front().ok()) return invalid;
    const QualType result = builtin(Builtin::int_);
    if (dependent(args.front())) return dependent_node({args.front()}, begin, end, result);
    const Ex operand = rvalue(args.front());
    if (!operand.ok()) return invalid;
    const QualType type = Types::unqualified(types().canonical(operand.type()));
    if (!types().is_floating(type)) {
      diag(operand.begin, Diag::builtin_fp_classify_operand, operand.type());
      return invalid;
    }
    if (!ast::native_values(ast::float_format(ins(), w_->target, type))) {
      diag(begin, Diag::extended_float_not_supported);
      return invalid;
    }
    const auto op = b.function == fp_isnan ? ast::BuiltinOp::fp_isnan
                  : b.function == fp_issignaling ? ast::BuiltinOp::fp_issignaling : ast::BuiltinOp::fp_signbit;
    return builtin_value_call(op, result, type, operand, begin, end);
  }
  if (b.function == fp_isinf || b.function == fp_isfinite || b.function == fp_isnormal || b.function == fp_classify) {
    // Type-generic like `__builtin_isnan`; the operand is the last argument. `__builtin_fpclassify`
    // first takes the `int` results for NaN, infinite, normal, subnormal and zero.
    const Ex invalid{NodeId::none, begin, end};
    const bool classify = b.function == fp_classify;
    if (!builtin_arity(classify ? 6 : 1, args.size(), begin)) return invalid;
    if (std::ranges::any_of(args, [](const Ex& a) { return !a.ok(); })) return invalid;
    const QualType result = builtin(Builtin::int_);
    if (any_dependent(args)) return dependent_node(args, begin, end, result);
    const Ex operand = rvalue(args.back());
    if (!operand.ok()) return invalid;
    const QualType type = Types::unqualified(types().canonical(operand.type()));
    if (!types().is_floating(type)) {
      diag(operand.begin, Diag::builtin_fp_classify_operand, operand.type());
      return invalid;
    }
    if (!ast::native_values(ast::float_format(ins(), w_->target, type))) {
      diag(begin, Diag::extended_float_not_supported);
      return invalid;
    }
    std::vector<Child> children;
    for (std::size_t i = 0; i + 1 < args.size(); ++i) {
      const Ex value = convert(args[i], result, args[i].begin);
      if (!value.ok()) return invalid;
      children.push_back(at(value, begin));
    }
    const Ex value = convert(operand, type, operand.begin);
    if (!value.ok()) return invalid;
    children.push_back(at(value, begin));
    const auto op = b.function == fp_isinf      ? ast::BuiltinOp::fp_isinf
                    : b.function == fp_isfinite ? ast::BuiltinOp::fp_isfinite
                    : b.function == fp_isnormal ? ast::BuiltinOp::fp_isnormal
                                                : ast::BuiltinOp::fp_classify;
    const ExprInfo info{result, ValueCategory::prvalue, 0};
    return node(ast::BuiltinCall{info, op, b_->list(children)}, begin, end, info);
  }
  if (b.function == fp_isgreater || b.function == fp_isgreaterequal || b.function == fp_isless ||
      b.function == fp_islessequal || b.function == fp_islessgreater || b.function == fp_isunordered) {
    // The `<math.h>` comparison macros: at least one operand is floating, and both are compared in
    // their common type after the usual arithmetic conversions ([expr.arith.conv]), as GCC and
    // Clang have it.
    const Ex invalid{NodeId::none, begin, end};
    if (!builtin_arity(2, args.size(), begin)) return invalid;
    if (std::ranges::any_of(args, [](const Ex& a) { return !a.ok(); })) return invalid;
    const QualType result = builtin(Builtin::int_);
    if (any_dependent(args)) return dependent_node(args, begin, end, result);
    const Ex l = rvalue(args[0]), r = rvalue(args[1]);
    if (!l.ok() || !r.ok()) return invalid;
    const QualType lt = Types::unqualified(types().canonical(l.type()));
    const QualType rt = Types::unqualified(types().canonical(r.type()));
    const auto common = types().is_floating(lt) || types().is_floating(rt) ? ast::usual_arithmetic(ins(), w_->target, lt, rt)
                                                                         : std::nullopt;
    if (!common) {
      diag(l.begin, Diag::builtin_fp_compare_operands, l.type(), r.type());
      return invalid;
    }
    if (!ast::native_values(ast::float_format(ins(), w_->target, *common))) {
      diag(begin, Diag::extended_float_not_supported);
      return invalid;
    }
    const Ex cl = convert(l, *common, l.begin), cr = convert(r, *common, r.begin);
    if (!cl.ok() || !cr.ok()) return invalid;
    const auto op = b.function == fp_isgreater        ? ast::BuiltinOp::fp_isgreater
                    : b.function == fp_isgreaterequal ? ast::BuiltinOp::fp_isgreaterequal
                    : b.function == fp_isless         ? ast::BuiltinOp::fp_isless
                    : b.function == fp_islessequal    ? ast::BuiltinOp::fp_islessequal
                    : b.function == fp_islessgreater  ? ast::BuiltinOp::fp_islessgreater
                                                      : ast::BuiltinOp::fp_isunordered;
    const ExprInfo info{result, ValueCategory::prvalue, 0};
    return node(ast::BuiltinCall{info, op, b_->list({at(cl, begin), at(cr, begin)})}, begin, end, info);
  }
  if (b.function == ctzg || b.function == clzg || b.function == popcountg || b.function == parityg ||
      b.function == ffsg || b.function == clrsbg) {
    // The GNU type-generic bit operations. Each returns an `int` prvalue and evaluates its operand
    // once; `ffsg` and `clrsbg` take a signed integer, the others an unsigned one. `ctzg` and
    // `clzg` take an optional `int` fallback, the result for a zero operand (docs/EXTENSIONS.md).
    const Ex invalid{NodeId::none, begin, end};
    const QualType result = builtin(Builtin::int_);
    const bool counts = b.function == ctzg || b.function == clzg;
    if (!(counts && args.size() == 2) && !builtin_arity(counts && args.size() > 2 ? 2 : 1, args.size(), begin)) return invalid;
    if (std::ranges::any_of(args, [](const Ex& a) { return !a.ok(); })) return invalid;
    if (any_dependent(args)) return dependent_node(args, begin, end, result);
    const Ex operand = rvalue(args[0]);
    if (!operand.ok()) return invalid;
    const QualType type = Types::unqualified(types().canonical(operand.type()));
    const bool wants_signed = b.function == ffsg || b.function == clrsbg;
    const auto kind = types().builtin_of(type);
    // Clang also counts the bits of a `bool`; GCC rejects it.
    const bool boolean = kind == Builtin::bool_;
    const bool bool_ok = boolean && !wants_signed && b.function != parityg && compatibility() == ast::Compatibility::clang;
    if (!kind || !ast::is_integral(*kind) || (boolean && !bool_ok) ||
        (!boolean && ast::is_signed(w_->target, *kind) != wants_signed)) {
      diag(operand.begin, wants_signed ? Diag::builtin_bit_signed_operand : Diag::builtin_bit_unsigned_operand, operand.type());
      return invalid;
    }
    std::vector<Child> children{at(operand, begin)};
    if (args.size() == 2) {
      // [conv.prom]: the fallback is an `int` after the integral promotions, as Clang requires.
      const Ex fallback = promote(args[1]);
      if (!fallback.ok()) return invalid;
      if (!types().is(fallback.type(), Builtin::int_)) {
        diag(fallback.begin, Diag::builtin_bit_fallback, args[1].type());
        return invalid;
      }
      children.push_back(at(fallback, begin));
    }
    const auto op = b.function == ctzg      ? ast::BuiltinOp::ctzg
                    : b.function == clzg    ? ast::BuiltinOp::clzg
                    : b.function == popcountg ? ast::BuiltinOp::popcountg
                    : b.function == parityg ? ast::BuiltinOp::parityg
                    : b.function == ffsg    ? ast::BuiltinOp::ffsg
                                            : ast::BuiltinOp::clrsbg;
    const ExprInfo info{result, ValueCategory::prvalue, 0};
    return node(ast::BuiltinCall{info, op, b_->list(children)}, begin, end, info);
  }
  if (b.function == clear_padding) return builtin_clear_padding(args, begin, end);
  if (b.function == coro_done || b.function == coro_resume || b.function == coro_destroy || b.function == coro_promise)
    return builtin_coro_call(b.function, std::move(args), begin, end);
  if (b.function == constant_p) {
    if (!builtin_arity(1, args.size(), begin)) return {NodeId::none, begin, end};
    return builtin_constant_probe(args.front(), begin, end);
  }
  if (b.function == operator_new || b.function == operator_delete)
    return builtin_allocation_call(b, std::move(args), begin, end, paren_at);
  if (b.function == library) {
    const std::string_view lname = lex::library_function_name(b);
    if (w_->target.is_wasm()) {
      const Ex invalid{NodeId::none, begin, end};
      if (lname == "memcpy" || lname == "memmove" || lname == "memset") {
        if (!builtin_arity(3, args.size(), begin)) return invalid;
        if (std::ranges::any_of(args, [](const Ex& a) { return !a.ok(); })) return invalid;
        const QualType vp = types().pointer(builtin(Builtin::void_));
        if (any_dependent(args)) return dependent_node(args, begin, end, vp);
        const QualType cvp = types().pointer(types().add_cv(builtin(Builtin::void_), Cv::const_));
        const QualType second_ty = lname == "memset" ? builtin(Builtin::int_) : cvp;
        const QualType size_ty = builtin(w_->target.size_type);
        const Ex a0 = convert(args[0], vp, args[0].begin);
        const Ex a1 = convert(args[1], second_ty, args[1].begin);
        const Ex a2 = convert(args[2], size_ty, args[2].begin);
        if (!a0.ok() || !a1.ok() || !a2.ok()) return invalid;
        const ExprInfo info{vp, ValueCategory::prvalue, 0};
        const auto op = lname == "memset" ? ast::BuiltinOp::wasm_memory_fill : ast::BuiltinOp::wasm_memory_copy;
        return node(ast::BuiltinCall{info, op, b_->list({at(a0, begin), at(a1, begin), at(a2, begin)})}, begin, end, info);
      }
      auto wasm_fp_op = [&](std::string_view n) -> std::optional<std::pair<ast::BuiltinOp, Builtin>> {
        if (n == "sqrtf") return {{ast::BuiltinOp::wasm_fp_sqrt, Builtin::float_}};
        if (n == "sqrt") return {{ast::BuiltinOp::wasm_fp_sqrt, Builtin::double_}};
        if (n == "ceilf") return {{ast::BuiltinOp::wasm_fp_ceil, Builtin::float_}};
        if (n == "ceil") return {{ast::BuiltinOp::wasm_fp_ceil, Builtin::double_}};
        if (n == "floorf") return {{ast::BuiltinOp::wasm_fp_floor, Builtin::float_}};
        if (n == "floor") return {{ast::BuiltinOp::wasm_fp_floor, Builtin::double_}};
        if (n == "truncf") return {{ast::BuiltinOp::wasm_fp_trunc, Builtin::float_}};
        if (n == "trunc") return {{ast::BuiltinOp::wasm_fp_trunc, Builtin::double_}};
        if (n == "nearbyintf" || n == "rintf") return {{ast::BuiltinOp::wasm_fp_nearest, Builtin::float_}};
        if (n == "nearbyint" || n == "rint") return {{ast::BuiltinOp::wasm_fp_nearest, Builtin::double_}};
        if (n == "copysignf") return {{ast::BuiltinOp::wasm_fp_copysign, Builtin::float_}};
        if (n == "copysign") return {{ast::BuiltinOp::wasm_fp_copysign, Builtin::double_}};
        return std::nullopt;
      };
      if (auto fp = wasm_fp_op(lname)) {
        const bool binary = fp->first == ast::BuiltinOp::wasm_fp_copysign;
        if (!builtin_arity(binary ? 2 : 1, args.size(), begin)) return invalid;
        if (std::ranges::any_of(args, [](const Ex& a) { return !a.ok(); })) return invalid;
        const QualType fty = builtin(fp->second);
        if (any_dependent(args)) return dependent_node(args, begin, end, fty);
        const Ex a0 = convert(args[0], fty, args[0].begin);
        if (!a0.ok()) return invalid;
        std::vector<Child> children{at(a0, begin)};
        if (binary) {
          const Ex a1 = convert(args[1], fty, args[1].begin);
          if (!a1.ok()) return invalid;
          children.push_back(at(a1, begin));
        }
        const ExprInfo info{fty, ValueCategory::prvalue, 0};
        return node(ast::BuiltinCall{info, fp->first, b_->list(children)}, begin, end, info);
      }
    }
    return builtin_library_call(*library_function_named(lname), std::move(args), begin, end);
  }
  if (b.function == add_overflow || b.function == sub_overflow || b.function == mul_overflow) {
    const auto op = b.function == add_overflow   ? ast::BuiltinOp::add_overflow
                    : b.function == sub_overflow ? ast::BuiltinOp::sub_overflow
                                                 : ast::BuiltinOp::mul_overflow;
    return builtin_overflow_call(op, args, begin, end);
  }
  if (b.function == nansl) {
    if (!builtin_arity(1, args.size(), begin) || !args.front().ok()) return {NodeId::none, begin, end};
    // The parser checked the written literal. The call's type is available independently
    // of the target's signaling NaN value.
    const ExprInfo info{builtin(Builtin::long_double), ValueCategory::prvalue, 0};
    return node(ast::BuiltinCall{info, ast::BuiltinOp::nansl, b_->list({at(args.front(), begin)})}, begin, end, info);
  }
  std::size_t want = b.function == fabs || b.function == nan ? 1 : 0;
  if (!builtin_arity(want, args.size(), begin)) return {NodeId::none, begin, end};
  if (std::ranges::any_of(args, [](const Ex& a) { return !a.ok(); })) return {NodeId::none, begin, end};
  Builtin kind = b.type == 'f' ? Builtin::float_ : b.type == 'l' ? Builtin::long_double : Builtin::double_;
  QualType t = builtin(kind);
  if (!ast::native_values(w_->target[kind].format)) {
    if (b.function == fabs) {
      const Ex& arg = args.front();
      if (!types().is_dependent(arg.type()) && !ics(arg, t).viable) {
        diag(arg.begin, Diag::no_conversion, arg.type(), t);
        return {NodeId::none, begin, end};
      }
      // Instantiation reparses the selected statement with bound arguments ([stmt.if]).
      if (dependent(arg)) return dependent_node({arg}, begin, end, t);
    }
    diag(begin, Diag::extended_float_not_supported);
    return {NodeId::none, begin, end};
  }
  switch (b.function) {
    case addressof:
    case launder:
    case atomic:
    case source_line:
    case source_location:
    case trap:
    case unreachable:
    case strlen:
    case ctz:
    case ctzl:
    case ctzg:
    case clzg:
    case popcount:
    case popcountl:
    case popcountll:
    case popcountg:
    case parityg:
    case ffsg:
    case clrsbg:
    case ctzll:
    case clzll:
    case clzl:
    case clz:
    case bswap16:
    case bswap32:
    case bswap64:
    case wasm_memory_size:
    case wasm_memory_grow:
    case complex:
    case fp_isnan:
    case fp_issignaling:
    case fp_signbit:
    case fp_isinf:
    case fp_isfinite:
    case fp_isnormal:
    case fp_classify:
    case fp_isgreater:
    case fp_isgreaterequal:
    case fp_isless:
    case fp_islessequal:
    case fp_islessgreater:
    case fp_isunordered:
    case library:
    case operator_new:
    case operator_delete:
    case constant_p:
    case add_overflow:
    case sub_overflow:
    case mul_overflow:
    case clear_padding:
    case return_address:
    case frame_address:
    case coro_done:
    case coro_resume:
    case coro_destroy:
    case coro_promise:
    case nansl: std::unreachable();  // Handled before floating type selection.
    case inf:
    case huge_val:
      return literal(t, w_->values.floating(t, std::numeric_limits<double>::infinity()), ValueCategory::prvalue, begin, end);
    case nan: {
      // The payload is a string literal's contents read as an unsigned integer: decimal, octal
      // after `0`, hexadecimal after `0x`; empty is 0. Its low bits, as many as fit, fill the
      // significand below the quiet bit, as GCC's do.
      Ex a = args[0];
      while (auto p = as<ast::Paren>(a)) a = {p->operand.id, a.begin + p->operand.at, a.end};
      auto lit = as<ast::Literal>(a);
      if (!lit) {
        // Another pointer: a run-time call of the C library's `nan`, `nanf` or `nanl`, as GCC and
        // Clang make it, as libycxx's `std::nan` does.
        const std::string_view name = b.type == 'f' ? "nanf" : b.type == 'l' ? "nanl" : "nan";
        return builtin_library_call(*library_function_named(name), std::move(args), begin, end);
      }
      std::optional<ast::Bits128> payload;
      if (auto text = lit ? w_->values.narrow_string(lit->value) : std::nullopt) {
        std::string_view s = *text;
        if (s.ends_with('\0')) s.remove_suffix(1);
        const u64 base = s.starts_with("0x") || s.starts_with("0X") ? 16 : s.starts_with('0') ? 8 : 10;
        if (base == 16) s.remove_prefix(2);
        ast::Bits128 v{};
        bool digits = true;
        for (const char c : s) {
          const char lower = char(c | 0x20);
          const u64 d = c >= '0' && c <= '9' ? u64(c - '0') : lower >= 'a' && lower <= 'f' ? u64(lower - 'a' + 10) : base;
          if (d >= base) {
            digits = false;
            break;
          }
          v = ast::wide::add(ast::wide::mul(v, ast::bits_of(base)), ast::bits_of(d));  // modulo 2^128
        }
        if (digits) payload = v;
      }
      if (!payload) {
        diag(args[0].begin, Diag::builtin_nan_string);
        return {NodeId::none, begin, end};
      }
      const fp::Bits bits = fp::quiet_nan(ast::fp_format(ast::float_format(ins(), w_->target, t)), ast::fp_bits(*payload));
      return literal(t, ast::float_value(ins(), w_->target, t, ast::bits_of(bits)), ValueCategory::prvalue, begin, end);
    }
    case fabs: return builtin_value_call(ast::BuiltinOp::fabs, t, t, args[0], begin, end);
  }
  std::unreachable();
}

auto Sema::va_call(lex::VaBuiltin builtin_op, Ex cursor, std::optional<Ex> source, std::optional<QualType> fetch, u32 begin, u32 end) -> Ex {
  const bool starts = builtin_op == lex::VaBuiltin::start || builtin_op == lex::VaBuiltin::legacy_start;
  const Ex invalid{NodeId::none, begin, end};
  if (starts) {
    const bool variadic = lambdas_.empty() ? variadic_function_body : types().rec(lambdas_.back().call_type).variadic;
    if (!variadic) {
      diag(begin, Diag::va_start_context);
      return invalid;
    }
  }
  if (!cursor.ok() || (source && !source->ok())) return invalid;
  QualType result = builtin(Builtin::void_);
  if (fetch) {
    result = Types::unqualified(types().canonical(*fetch));
    if (!types().is_dependent(result) && !types().is_pointer(result)) {
      auto b = types().builtin_of(result);
      // AAPCS64 and WebAssembly va_lists also read a binary128 long double (#1991, #2549),
      // and WebAssembly reads 128-bit integers, _Complex types, and trivially-copyable records.
      const bool wasm_va = w_->target.va_list == ast::VaList::void_pointer;
      const bool quad = b == Builtin::long_double &&
                        (w_->target.va_list == ast::VaList::aapcs64 || wasm_va);
      const bool wasm_i128 = wasm_va && (b == Builtin::int128 || b == Builtin::unsigned_int128);
      const bool wasm_complex = wasm_va && types().is_complex(result);
      bool wasm_record = false;
      if (wasm_va && types().is_class(result)) {
        if (!require_complete(result, begin)) return invalid;
        const ClassRec* record = class_rec(types().class_of(result));
        wasm_record = record && record->trivially_copyable(compatibility()) == true;
      }
      if (b != Builtin::int_ && b != Builtin::unsigned_int && b != Builtin::long_ &&
          b != Builtin::unsigned_long && b != Builtin::long_long && b != Builtin::unsigned_long_long &&
          b != Builtin::double_ && !quad && !wasm_i128 && !wasm_complex && !wasm_record) {
        diag(begin, Diag::va_arg_type, *fetch);
        return invalid;
      }
    }
  }

  // System V: a local va_list decays to a pointer to its single record; an adjusted parameter
  // is already a pointer. The pointee's identity and cv-qualifiers must match in either case.
  // Apple arm64 (`char*`), WebAssembly (`void*`), and AAPCS64 (a record): each operation takes
  // the address of the va_list variable directly.
  const QualType va_list = w_->builtin_va_list();
  const bool pointer_list = w_->target.va_list != ast::VaList::sysv_x86_64;
  const QualType pointer = types().pointer(pointer_list ? va_list : types().rec(va_list).inner);
  auto normalize = [&](Ex e) {
    if (dependent(e)) return e;
    if (pointer_list) {
      if (!e.glvalue() || types().canonical(e.type()) != types().canonical(va_list)) {
        diag(e.begin, Diag::va_list_operand, e.type());
        return Ex{NodeId::none, e.begin, e.end};
      }
      return builtin_address_of(e, e.begin, e.end, e.begin);
    }
    Ex p = rvalue(e);
    if (p.ok() && types().canonical(p.type()) != pointer) {
      diag(e.begin, Diag::va_list_operand, e.type());
      return Ex{NodeId::none, e.begin, e.end};
    }
    return p;
  };
  cursor = normalize(cursor);
  if (source) source = normalize(*source);
  if (!cursor.ok() || (source && !source->ok())) return invalid;

  std::vector<Ex> args{cursor};
  if (source) args.push_back(*source);
  if (types().is_dependent(result) || std::ranges::any_of(args, [&](Ex e) { return dependent(e); }))
    return dependent_node(args, begin, end, result);
  std::vector<ast::Child> children;
  for (Ex e : args) children.push_back(at(e, begin));
  ast::VaOp op = starts ? ast::VaOp::start :
                 fetch ? ast::VaOp::arg : source ? ast::VaOp::copy : ast::VaOp::end;
  ExprInfo info{result, ValueCategory::prvalue, 0};
  return node(ast::VariadicBuiltin{info, op, b_->list(children)}, begin, end, info);
}

void Sema::diagnose_module_inline_reference(EntityId entity, u32 at) {
  if (!module_inline_exposure_owner || entity == EntityId::none) return;
  const auto& referenced = w_->entities.rec(entity);
  if (referenced.kind != EntityKind::function || referenced.linkage != ast::Linkage::internal ||
      (referenced.scope != EntityId::none && w_->entities.rec(referenced.scope).kind != EntityKind::namespace_))
    return;
  Diag diagnostic = Diag::module_inline_exposure;
  if (compatibility() == ast::Compatibility::gcc) {
    if (unevaluated || no_return_deduction) return;
    diagnostic = Diag::module_inline_exposure_gcc;
  } else if (compatibility() == ast::Compatibility::clang) {
    diagnostic = Diag::module_inline_exposure_clang;
  }
  const auto location = diagnostic_location(at);
  if (std::ranges::any_of(*diags_, [&](const engine::Diagnostic& seen) {
        return seen.id == diag_id(diagnostic) && seen.at == location;
      })) return;
  diag_at(location, diagnostic, referenced.name, *module_inline_exposure_owner);
}

void Sema::diagnose_module_inline_overloads(std::span<const ast::DeclSema> candidates, u32 at) {
  // [basic.link]/13: the id-expression names functions in its overload set before selection.
  if (module_inline_exposure_owner && compatibility() == ast::Compatibility::spec)
    for (const ast::DeclSema& candidate : candidates) diagnose_module_inline_reference(candidate.entity, at);
}

auto Sema::decls_expr(std::vector<ast::DeclSema> found, bool any, NameId name, u32 begin, u32 end,
                     bool callee, ExprLookup lookup, std::optional<u32> name_at) -> Ex {
  std::erase_if(found, [](const ast::DeclSema& d) { return d.kind == ast::DeclKind::namespace_; });
  // Class and enumeration names can be hidden by other declarations ([basic.lookup.general]/4).
  if (lookup != ExprLookup::qualified_namespace) {
    auto tag = [](const ast::DeclSema& d) { return d.kind == ast::DeclKind::class_ || d.kind == ast::DeclKind::enum_; };
    if (std::ranges::any_of(found, [&](const ast::DeclSema& d) { return !tag(d); })) std::erase_if(found, tag);
  }
  if (found.empty()) {
    if (!any && callee) {
      ExprInfo info{builtin(Builtin::dependent), ValueCategory::lvalue, 0};
      return node(ast::DepName{info, name}, begin, end, info);
    }
    if (!any) undeclared(begin, name);
    return {NodeId::none, begin, end};
  }
  // Several functions: an overload set, resolved by the call ([over.match]); the latest
  // declaration of each gives its type.
  const ast::DeclSema& d = found.back();
  std::vector<ast::DeclSema> set;
  for (auto o = found.rbegin(); o != found.rend(); ++o)
    if (!std::ranges::any_of(set, [&](const ast::DeclSema& x) { return x.entity == o->entity; })) set.push_back(*o);
  bool adl = lookup == ExprLookup::unqualified_namespace && std::ranges::all_of(set, [&](const ast::DeclSema& x) {
    if (x.kind != ast::DeclKind::function) return false;
    EntityId scope = w_->entities.rec(x.entity).scope;
    return scope == EntityId::none || w_->entities.rec(scope).kind == EntityKind::namespace_;
  });
  bool templ = std::ranges::any_of(set, [](const ast::DeclSema& x) { return (x.flags & decl_flag::template_) != 0; });
  if (set.size() > 1 || templ) {
    if (!std::ranges::all_of(set, [](const ast::DeclSema& x) { return x.kind == ast::DeclKind::function; })) {
      diag(name_at.value_or(begin), Diag::ambiguous_name, name);  // [basic.lookup.general]/1: two entities
      return {NodeId::none, begin, end};
    }
    diagnose_module_inline_overloads(set, begin);
    ExprInfo info{builtin(Builtin::overload_set), ValueCategory::lvalue, 0};
    Ex r = node(ast::DeclRef{info, d.entity}, begin, end, info);
    if (adl) unqualified_[std::to_underlying(r.id)] = set;
    overloads_[std::to_underlying(r.id)] = std::move(set);
    return r;
  }
  const bool immediate = d.kind == ast::DeclKind::function && (d.flags & decl_flag::consteval_);
  if (immediate) consteval_.insert(std::to_underlying(d.entity));
  if (d.kind == ast::DeclKind::function && (d.flags & decl_flag::deleted)) deleted_.insert(std::to_underlying(d.entity));
  if (is_type(d.kind)) {  // [expr.prim.id]: a type is not an expression
    diag(begin, Diag::type_as_expression, name);
    return {NodeId::none, begin, end};
  }
  if (d.kind == ast::DeclKind::enumerator) return enumerator(d.entity, d.type, begin, end);
  if (d.anonymous_union_object != EntityId::none) {
    const QualType type = w_->entities.rec(d.anonymous_union_object).type;
    const ExprInfo info{type, ValueCategory::lvalue, 0};
    const Ex object = node(ast::DeclRef{info, d.anonymous_union_object}, begin, end, info);
    return member(object, false, name, end, begin, begin);
  }
  if (d.kind == ast::DeclKind::function && ins().names.spelling(name) == "main" &&
      w_->entities.rec(d.entity).scope == EntityId::none) {
    diag(begin, Diag::main_named);  // [basic.start.main]/3: main shall not be used
    return {NodeId::none, begin, end};
  }
  QualType dt = d.type;
  if (d.kind == ast::DeclKind::function && !(adl && callee)) {
    auto t = deduced_function(d.entity, d.type, begin);
    if (!t) return {NodeId::none, begin, end};
    dt = *t;
    diagnose_module_inline_reference(d.entity, begin);
  } else if (d.kind == ast::DeclKind::function && compatibility() == ast::Compatibility::spec) {
    diagnose_module_inline_reference(d.entity, begin);
  }
  u8 flags = 0;
  if (immediate) {
    EntityId scope = w_->entities.rec(d.entity).scope;
    flags = immediate_reference_flags(scope == EntityId::none || w_->entities.rec(scope).kind == EntityKind::namespace_);
  }
  ExprInfo info{types().referee(dt), ValueCategory::lvalue, flags};
  bool object_reference = types().is_reference(dt) && !types().is_function(info.type);
  Ex r = node(ast::DeclRef{info, d.entity, object_reference}, begin, end, info);
  if (adl) unqualified_[std::to_underlying(r.id)] = {d};
  if (d.kind == ast::DeclKind::function)
    if (auto ds = found_defaults(d); !ds.empty()) defaults_[std::to_underlying(r.id)] = std::move(ds);
  declared_types_[std::to_underlying(r.id)] = dt;
  return r;
}

auto Sema::integer_literal(const lex::Literal& lit, u32 begin, u32 end) -> Ex {
  bool decimal = lit.base == 10;
  std::vector<Builtin> list;
  auto add = [&](std::initializer_list<Builtin> bs) { list.insert(list.end(), bs); };
  switch (lit.int_suffix) {
  case lex::IntSuffix::none:
    if (decimal) add({Builtin::int_, Builtin::long_, Builtin::long_long});
    else add({Builtin::int_, Builtin::unsigned_int, Builtin::long_, Builtin::unsigned_long, Builtin::long_long,
              Builtin::unsigned_long_long});
    break;
  case lex::IntSuffix::u: add({Builtin::unsigned_int, Builtin::unsigned_long, Builtin::unsigned_long_long}); break;
  case lex::IntSuffix::l:
    if (decimal) add({Builtin::long_, Builtin::long_long});
    else add({Builtin::long_, Builtin::unsigned_long, Builtin::long_long, Builtin::unsigned_long_long});
    break;
  case lex::IntSuffix::ul: add({Builtin::unsigned_long, Builtin::unsigned_long_long}); break;
  case lex::IntSuffix::ll:
    if (decimal) add({Builtin::long_long});
    else add({Builtin::long_long, Builtin::unsigned_long_long});
    break;
  case lex::IntSuffix::ull: add({Builtin::unsigned_long_long}); break;
  case lex::IntSuffix::z:
  case lex::IntSuffix::uz: add({lit.int_suffix == lex::IntSuffix::z ? Builtin::long_ : Builtin::unsigned_long}); break;
  }
  Builtin chosen = Builtin::long_long;
  bool fits = false;
  for (Builtin k : list) {
    IntShape s = shape(w_->target, k);
    u64 max = s.is_signed ? (u64{1} << (s.bits - 1)) - 1 : (s.bits == 64 ? ~u64{0} : (u64{1} << s.bits) - 1);
    if (!lit.overflow && lit.value <= max) {
      chosen = k;
      fits = true;
      break;
    }
  }
  // A value no listed type holds was diagnosed by the lexer (integer_too_large), or is
  // ill-formed here; `long long` keeps analysis going.
  if (!fits) {
    if (!lit.overflow) diag(begin, Diag::integer_literal_too_large);  // [lex.icon]/3
    chosen = list.back();
  }
  QualType t = builtin(chosen);
  return literal(t, w_->values.integer(t, lit.value), ValueCategory::prvalue, begin, end);
}

auto Sema::numeric_user_literal(NameId name, const lex::Literal& lit, lex::Tk number, u32 begin, u32 end) -> Ex {
  Ex callee = name_expr(name, begin, end, true);
  if (!callee.ok()) return callee;
  Ex fail{NodeId::none, begin, end};
  if (as<ast::DepName>(callee)) {
    undeclared(begin, name);
    return fail;
  }
  const bool integer = number == lex::Tk::int_lit;
  const auto cooked_form = integer ? LiteralOperatorForm::integer : LiteralOperatorForm::floating;
  bool cooked = false, raw = false, numeric_template = false;
  auto record = [&](QualType type) {
    auto form = literal_operator_form(type);
    cooked |= form == cooked_form;
    raw |= form == LiteralOperatorForm::raw;
  };
  if (auto it = overloads_.find(std::to_underlying(callee.id)); it != overloads_.end()) {
    for (const ast::DeclSema& d : it->second) {
      if (d.flags & decl_flag::template_) numeric_template |= numeric_literal_template(ins().seqs.elements(d.template_params));
      else record(d.type);
    }
  } else {
    record(callee.type());
  }
  if (cooked) {
    if (!integer) return call(callee, {float_literal(lit, begin, end)}, end, begin);
    if (lit.overflow) {
      diag(begin, Diag::integer_literal_too_large);
      return fail;
    }
    lex::Literal arg;
    arg.base = lit.base;
    arg.int_suffix = lex::IntSuffix::ull;
    arg.value = lit.value;
    return call(callee, {integer_literal(arg, begin, end)}, end, begin);
  }
  if (raw && !numeric_template) {
    const auto spelling = lex::raw_numeric_spelling(lit);
    Ex argument = string_lvalue(Builtin::char_, std::vector<u32>(spelling.begin(), spelling.end()), begin, end);
    return call(callee, {argument}, end, begin);
  }
  if (raw && numeric_template) diag(begin, Diag::integer_literal_operator_conflict);
  else if (numeric_template) diag(begin, Diag::integer_literal_operator_unsupported);
  else diag(begin, integer ? Diag::integer_literal_operator_missing : Diag::floating_literal_operator_missing, name);
  return fail;
}

auto Sema::string_user_literal(NameId name, const lex::Literal& lit, u32 begin, u32 end) -> Ex {
  Ex callee = name_expr(name, begin, end, true);
  if (!callee.ok()) return callee;
  if (as<ast::DepName>(callee)) {
    undeclared(begin, name);
    return {NodeId::none, begin, end};
  }
  // [lex.ext]: a viable string literal operator template takes precedence over the cooked call.
  // Its argument cannot be matched yet (#289). Numeric literal templates cannot take this string.
  if (auto it = overloads_.find(std::to_underlying(callee.id)); it != overloads_.end()) {
    for (const ast::DeclSema& d : it->second) {
      if ((d.flags & decl_flag::template_) && !numeric_literal_template(ins().seqs.elements(d.template_params))) {
        diag(begin, Diag::string_literal_operator_template_unsupported);
        return {NodeId::none, begin, end};
      }
    }
  }
  // The decoded, concatenated spelling counts code units. The array adds a terminator after them.
  const QualType size_type = builtin(w_->target.size_type);
  Ex length = literal(size_type, w_->values.integer(size_type, lit.units.size()), ValueCategory::prvalue, begin, end);
  return call(callee, {string_literal(lit, begin, end), length}, end, begin);
}

auto Sema::pretty_function(u32 begin, u32 end) -> Ex {
  if (!in_function_body || !lambdas_.empty() || current_function == EntityId::none || !namespace_scoped(current_function)) {
    diag(begin, Diag::pretty_function_context);
    return {NodeId::none, begin, end};
  }
  const EntityRec& function = w_->entities.rec(current_function);
  // BodyAnalysis replays the expression with the selected specialization as current_function.
  // The unbound body knows neither the bytes nor the resulting array bound.
  if (function.kind == EntityKind::function_template)
    return dependent_node({}, begin, end, std::nullopt, ValueCategory::lvalue, expr_flag::type_dependent);

  const TypeRec signature = types().rec(function.type);
  std::string spelling;
  // Reading the declaration avoids asking for the return type the body is still deducing.
  bool have_result = true;
  if (types().has_placeholder(signature.inner)) spelling = types().spell(signature.inner);
  else have_result = append_pretty_type(spelling, signature.inner);
  spelling += ' ';
  if (!have_result || !append_pretty_name(spelling, current_function, /*function_scope=*/true) ||
      !append_pretty_parameters(spelling, signature)) {
    diag(begin, Diag::pretty_function_spelling);
    return {NodeId::none, begin, end};
  }
  if (function.templ != EntityId::none) {
    // Overloads can have the same substituted signature and arguments. Discriminate their
    // patterns using the declaration's semantic key, independent of its instantiation point.
    const EntityRec& pattern = w_->entities.rec(function.templ);
    const auto identity = ast::mix(ast::mix(types().fp(types().canonical(pattern.type)), pattern.head), pattern.constraints);
    spelling += std::format(" [template {:016x}{:016x}]", identity.hi, identity.lo);
  }
  std::vector<u32> units;
  units.reserve(spelling.size() + 1);
  for (unsigned char byte : spelling) units.push_back(byte);
  return string_lvalue(Builtin::char_, std::move(units), begin, end);
}

auto Sema::append_pretty_args(std::string& text, std::span<const TemplateArg> args) -> bool {
  const char* separator = "<";
  for (const TemplateArg& arg : args) {
    text += separator;
    separator = ", ";
    switch (arg.kind) {
      case TemplateArgKind::type:
        if (!append_pretty_type(text, arg.type)) return false;
        break;
      case TemplateArgKind::pack:
        text += "pack";
        if (!append_pretty_args(text, ins().seqs.elements(arg.elems))) return false;
        break;
      case TemplateArgKind::template_:
        text += "template<";
        if (arg.templ == EntityId::none || !append_pretty_name(text, arg.templ)) return false;
        text += '>';
        break;
      case TemplateArgKind::value: {
        text += "value<";
        if (!append_pretty_type(text, arg.type)) return false;
        const auto& values = ins().values;
        std::optional<ast::Bits128> bits;
        if (values.is<ast::VInt>(arg.value)) bits = values.get<ast::VInt>(arg.value).bits;
        if (values.is<ast::VFloat>(arg.value)) bits = values.get<ast::VFloat>(arg.value).bits;
        if (bits) text += std::format(", 0x{:016x}{:016x}>", bits->hi, bits->lo);
        else if (values.is<ast::VNullptr>(arg.value)) text += ", nullptr>";
        else return false;
        break;
      }
    }
  }
  if (args.empty()) text += '<';
  text += '>';
  return true;
}

auto Sema::append_pretty_type(std::string& text, QualType t) -> bool {
  t = types().canonical(t);
  const TypeRec type = types().rec(t);
  if (const Cv cv = Types::cv(t); cv != Cv::none) {
    text += pretty_cv(cv);
    text += ' ';
  }
  switch (type.kind) {
    case TypeKind::builtin:
      if (type.builtin <= Builtin::long_double || ast::is_value_floating(type.builtin)) text += sema::spelling(type.builtin);
      else if (type.builtin == Builtin::meta_info) text += "std::meta::info";
      else return false;
      return true;
    case TypeKind::class_:
    case TypeKind::enum_:
      return append_pretty_name(text, type.entity);
    case TypeKind::function:
      text += "function<";
      if (!append_pretty_type(text, type.inner) || !append_pretty_parameters(text, type)) return false;
      break;
    case TypeKind::pointer:
      text += "pointer<";
      if (!append_pretty_type(text, type.inner)) return false;
      break;
    case TypeKind::member_pointer:
      text += "member_pointer<";
      if (!append_pretty_type(text, type.member_owner)) return false;
      text += ", ";
      if (!append_pretty_type(text, type.inner)) return false;
      break;
    case TypeKind::reference:
      text += type.rvalue_ref ? "rvalue_reference<" : "lvalue_reference<";
      if (!append_pretty_type(text, type.inner)) return false;
      break;
    case TypeKind::array:
      text += "array<";
      if (type.bound_value != ConstId::none) {
        if (!ins().values.is<ast::VInt>(type.bound_value)) return false;
        text += std::to_string(type.bound);
      }
      text += ", ";
      if (!append_pretty_type(text, type.inner)) return false;
      break;
    default:
      return false;
  }
  text += '>';
  return true;
}

auto Sema::address_matches(const AddressSet& set, std::optional<QualType> fn, bool tie_break) -> std::vector<AddressMatch> {
  const auto ex = explicit_args_.find(std::to_underlying(set.name.id));
  const bool explicit_id = ex != explicit_args_.end();
  const std::span<const TemplateArg> args = explicit_id ? std::span<const TemplateArg>(ex->second) : std::span<const TemplateArg>();
  const auto target = fn.transform([&](QualType t) { return types().canonical(t); });
  auto matches_target = [&](QualType type) {
    return !target || types().canonical(type) == *target || types().function_pointer_conversion(type, *target);
  };
  std::vector<AddressMatch> found;
  for (const ast::DeclSema& d : *set.decls) {
    if (!(d.flags & decl_flag::template_)) {
      if (explicit_id || !constraints_satisfied(d)) continue;
      const auto ft = types().has_placeholder(types().rec(d.type).inner) ? q_->deduced_type(d.entity).type : std::optional(d.type);
      if (ft && matches_target(*ft)) found.push_back({d.entity, *ft, &d});
      continue;
    }
    Templates t = templates();
    // A pattern whose exception specification is decided per specialization is written
    // potentially throwing: deduce from the target without its `noexcept`, and match the
    // specialization's own type against the target below.
    auto deduced = t.deduce_declaration(d, fn, args, true);
    if (!deduced && fn && types().rec(*fn).fn_noexcept) {
      const TypeRec r = types().rec(*fn);
      deduced = t.deduce_declaration(d, types().function(r.inner, r.params, r.variadic, r.linkage, r.fn_cv, r.fn_ref), args, true);
    }
    if (!deduced || !constraints_satisfied(d, *deduced)) continue;
    auto ft = t.specialization_type(d, *deduced);
    if (!ft) continue;
    EntityId f = specialization(d, *deduced, *ft);
    if (types().has_placeholder(types().rec(*ft).inner)) ft = q_->deduced_type(f).type;
    // Its exception specification is needed only once it is selected (`overload_address`), so
    // its written, potentially-throwing form may stand for a non-throwing one here.
    if (ft && (matches_target(*ft) || (target && types().rec(*target).fn_noexcept && matches_target(with_noexcept(*ft)))))
      found.push_back({f, *ft, &d});
  }
  if (!tie_break) return found;
  auto better = [&](const AddressMatch& a, const AddressMatch& b) {
    const bool at = (a.decl->flags & decl_flag::template_) != 0;
    const bool bt = (b.decl->flags & decl_flag::template_) != 0;
    if (at != bt) return !at;
    Templates t = templates();
    if (at) {
      auto [ab, ba] = t.address_ordering(*a.decl, *b.decl);
      if (ab != ba) return ab;
      if (!ab || !equivalent_for_constraints(*a.decl, *b.decl)) return false;
      return template_at_least_as_constrained(t, a.decl->constraints, b.decl->constraints) &&
             !template_at_least_as_constrained(t, b.decl->constraints, a.decl->constraints);
    }
    return t.subsumes(a.decl->constraints, b.decl->constraints) && !t.subsumes(b.decl->constraints, a.decl->constraints);
  };
  std::vector<AddressMatch> remaining;
  for (const AddressMatch& a : found)
    if (std::ranges::none_of(found, [&](const AddressMatch& b) { return &a != &b && better(b, a); }))
      remaining.push_back(a);
  return remaining;
}

auto Sema::resolve_address(Ex e, const AddressSet& set, std::optional<QualType> fn, u32 at_, bool tie_break) -> Ex {
  auto found = address_matches(set, fn, tie_break);
  NameId name = set.decls->empty() ? no_name() : w_->entities.rec(set.decls->front().entity).name;
  Ex fail{NodeId::none, e.begin, e.end};
  if (found.empty()) {
    if (fn) diag(at_, Diag::overload_address_none, name, *fn);
    else diag(at_, Diag::overload_address, name);
    return fail;
  }
  if (found.size() != 1) {
    diag(at_, Diag::overload_address_ambiguous, name);
    return fail;
  }
  AddressMatch match = found.front();
  // The selected specialization's exception specification ([except.spec]/13): part of its type
  // and identity, as when it is called, and the target must accept it ([conv.fctptr]).
  if (match.decl->flags & decl_flag::template_) {
    auto resolved = q_->replay_member_exception(*this, *match.decl, match.entity, match.type);
    if (!resolved) return fail;
    if (*resolved != match.type) {
      match.type = *resolved;
      match.entity = specialization(*match.decl, w_->entities.rec(match.entity).args, match.type);
    }
    if (fn && types().canonical(match.type) != types().canonical(*fn) && !types().function_pointer_conversion(match.type, *fn)) {
      diag(at_, Diag::overload_address_none, name, *fn);
      return fail;
    }
  }
  if (auto it = bound_.find(std::to_underlying(set.name.id)); it != bound_.end()) {
    const Bound& member = it->second;
    if (!check_access(member.cls, match.decl->entity, name, member.name_at, member.naming)) return fail;
  }
  if (match.decl->flags & decl_flag::deleted) {
    diag(set.name.begin, Diag::deleted_function, name);
    return fail;
  }
  diagnose_module_inline_reference(match.entity, set.name.begin);
  // Taking a specialization's address in a potentially-evaluated expression demands its
  // definition ([temp.inst]/4, [basic.def.odr]).
  if (!unevaluated && (match.decl->flags & decl_flag::template_))
    demands.push_back({match.entity, ast::Loc{item_, loc_base_ + set.name.begin}});
  const bool immediate = (match.decl->flags & decl_flag::consteval_) != 0 ||
      (!unevaluated && (match.decl->flags & (decl_flag::template_ | decl_flag::constexpr_)) ==
                           (decl_flag::template_ | decl_flag::constexpr_) && q_->is_immediate_function(match.entity));
  if (immediate) consteval_.insert(std::to_underlying(match.entity));
  ExprInfo info{match.type, ValueCategory::lvalue, immediate_reference_flags(immediate)};
  Ex r = node(ast::DeclRef{info, match.entity}, set.name.begin, set.name.end, info);
  if (!set.address) return {r.id, e.begin, e.end, r.info};
  ExprInfo pi{types().pointer(match.type), ValueCategory::prvalue, 0};
  return node(ast::Unary{pi, ast::UnaryOp::address_of, at(r, e.begin)}, e.begin, e.end, pi);
}

auto Sema::resolve_decltype_operand(Ex e, u32 at_) -> Ex {
  if (!e.ok() || dependent(e)) return e;
  if (auto set = address_set(e)) {
    const bool explicit_id = explicit_args_.contains(std::to_underlying(set->name.id));
    const bool single_nontemplate =
        !explicit_id && set->decls->size() == 1 && !(set->decls->front().flags & decl_flag::template_);
    if (!explicit_id && !single_nontemplate) {
      NameId name = no_name();
      if (!set->decls->empty()) name = w_->entities.rec(set->decls->front().entity).name;
      else if (auto it = bound_.find(std::to_underlying(set->name.id)); it != bound_.end() && !it->second.cands.empty())
        name = w_->entities.rec(it->second.cands.front()->entity).name;
      diag(at_, Diag::overload_address, name);
      return {NodeId::none, e.begin, e.end};
    }
    if (auto it = bound_.find(std::to_underlying(set->name.id)); it != bound_.end()) {
      std::vector<ast::DeclSema> non_statics;
      for (const MemberDeclRec* member : it->second.cands) {
        if (member->is_static) continue;
        if (member->is_template) {
          if (explicit_id)
            if (auto d = q_->template_decl(member->entity)) non_statics.push_back(*d);
        } else if (!explicit_id) {
          ast::DeclSema d{};
          d.entity = member->entity;
          d.type = member->type;
          d.kind = ast::DeclKind::function;
          d.flags = member->is_deleted ? decl_flag::deleted : 0;
          d.constraints = member->ineligible ? unsatisfiable_constraint() : member->constraints;
          non_statics.push_back(d);
        }
      }
      if (!non_statics.empty()) {
        AddressSet ns_set{set->name, set->address, &non_statics};
        auto ns_matches = address_matches(ns_set, std::nullopt, /*tie_break=*/false);
        if (!ns_matches.empty()) {
          auto st_matches = address_matches(*set, std::nullopt, /*tie_break=*/false);
          const NameId name = w_->entities.rec(it->second.cands.front()->entity).name;
          if (!st_matches.empty() || ns_matches.size() > 1) {
            diag(at_, Diag::overload_address_ambiguous, name);
            return {NodeId::none, e.begin, e.end};
          }
          if (set->address) diag(at_, Diag::member_pointer_values);
          else diag(at_, Diag::bound_member_not_called, name);
          return {NodeId::none, e.begin, e.end};
        }
      }
    }
    return resolve_address(e, *set, std::nullopt, at_, /*tie_break=*/false);
  }
  if (is_bound_member(e)) {
    const NameId name = as<ast::Member>(e) ? w_->entities.rec(as<ast::Member>(e)->member).name : no_name();
    diag(at_, Diag::bound_member_not_called, name);
    return {NodeId::none, e.begin, e.end};
  }
  // [dcl.fct.def.delete]/2: naming a deleted non-template function in decltype / requires is ill-formed.
  Ex probe = e;
  while (auto p = as<ast::Paren>(probe)) probe = {p->operand.id, probe.begin + p->operand.at, probe.end, p->info};
  if (auto u = as<ast::Unary>(probe); u && u->op == ast::UnaryOp::address_of) {
    probe = {u->operand.id, probe.begin + u->operand.at, probe.end, probe.info};
    while (auto p = as<ast::Paren>(probe)) probe = {p->operand.id, probe.begin + p->operand.at, probe.end, p->info};
  }
  if (auto ref = as<ast::DeclRef>(probe); ref && deleted_.contains(std::to_underlying(ref->entity))) {
    diag(probe.begin, Diag::deleted_function, w_->entities.rec(ref->entity).name);
    return {NodeId::none, e.begin, e.end};
  }
  return e;
}

auto Sema::rvalue(Ex e) -> Ex {
  if (auto c = e.ok() ? const_captures_.find(std::to_underlying(e.id)) : const_captures_.end(); c != const_captures_.end())
    return literal(Types::unqualified(e.type()), c->second, ValueCategory::prvalue, e.begin, e.end);
  if (auto set = address_set(e)) {
    diag(e.begin, Diag::overload_address, w_->entities.rec(set->decls->front().entity).name);
    return {NodeId::none, e.begin, e.end};
  }
  if (is_bound_member(e)) {
    diag(e.begin, Diag::bound_member_not_called, w_->entities.rec(as<ast::Member>(e)->member).name);
    return {NodeId::none, e.begin, e.end};
  }
  if (!e.ok() || !e.glvalue() || dependent(e)) return e;
  QualType t = e.type();
  // Reading an integral potential result usable in constant expressions does not odr-use it.
  if (types().is_integral(t) && !Types::is_volatile(types().canonical(t)))
    if (auto value = non_odr_use_read(e, Types::unqualified(t), /*fold_static_members=*/true)) return *value;
  if (!unevaluated && is_data_member_pointer(t) && object_cv(t) == Cv::const_) {
    NodeId id = e.id;
    while (ast::kind_of(id) == ast::Nodes::index_of<ast::Paren>()) id = b_->get<ast::Paren>(id).operand.id;
    Ex object{id, e.begin, e.end, e.info};
    std::optional<ConstId> v;
    if (auto local = as<ast::LocalRef>(object)) v = local_values_[local->local];
    if (auto decl = as<ast::DeclRef>(object); decl && !decl->reference) v = q_->constant_value(decl->entity);
    if (v && ins().values.is<ast::VMemberPtr>(*v))
      return literal(object_unqualified(t), *v, ValueCategory::prvalue, e.begin, e.end);
  }
  if (types().is_array(t)) {
    QualType p = types().pointer(types().rec(t).inner);
    return convert_node(e, ast::ConversionKind::array_to_pointer, p);
  }
  if (types().is_function(t)) return convert_node(e, ast::ConversionKind::function_to_pointer, types().pointer(t));
  if (unevaluated == 0 && !require_supported_virtual_layout(t, e.begin)) return {NodeId::none, e.begin, e.end};
  return convert_node(e, ast::ConversionKind::lvalue_to_rvalue, Types::unqualified(t));
}

auto Sema::decay_copy(Ex operand, u32 begin, u32 end, bool replay_body) -> Ex {
  if (!operand.ok()) return operand;
  const auto supported = [&](QualType type) {
    return (types().is_scalar(type) && !types().is_member_pointer(type)) || types().is_class(type);
  };
  if (dependent(operand)) {
    // [temp.dep.expr]: a value-dependent operand can still determine the prvalue type.
    // [temp.deduct.call]: decay the operand's type without evaluating or converting it.
    std::optional<QualType> type;
    if (!types().is_dependent(operand.type())) type = ast::adjust_parameter(ins(), types().canonical(operand.type()));
    if (!type || supported(*type)) {
      // Instantiation analyses the concrete copy: a function template body or a
      // requires-expression is replayed with its arguments ([temp.inst], [temp.constr.atomic]).
      // This node supplies no canonical template argument value.
      u8 flags = expr_flag::unrepresented_value;
      if (replay_body) flags |= expr_flag::deferred_decay_copy;
      if (!type) flags |= expr_flag::type_dependent;
      return dependent_node({operand}, begin, end, type, ValueCategory::prvalue, flags);
    }
  } else if (QualType decayed = ast::adjust_parameter(ins(), types().canonical(operand.type())); types().is_class(decayed)) {
    // [expr.type.conv]/2: one parenthesized expression is the cast `(T)e`, a direct-initialization
    // ([expr.static.cast]/4); a braced one with an element of the class itself initializes from
    // it ([dcl.init.list]/3.2). A prvalue of the class initializes the result itself
    // ([dcl.init.general]/16.6.1).
    return functional_cast(decayed, {operand}, begin, end);
  } else {
    if (types().is_array(operand.type()) && !operand.glvalue())
      operand = materialize(operand, operand.type(), false);
    Ex value = rvalue(operand);
    if (!value.ok()) return value;
    QualType type = Types::unqualified(value.type());
    if (supported(type)) {
      if (value.info.bit_width)
        return convert_node(value, ast::ConversionKind::integral, type);
      return convert(value, type, begin);
    }
  }
  diag(begin, Diag::not_supported, lex::Tk::kw_auto);
  return {NodeId::none, operand.begin, operand.end};
}

auto Sema::convert(Ex e, QualType to, u32 at_, bool preserve_conversion_result) -> Ex {
  if (!e.ok()) return e;
  if (dependent(e) || types().is_dependent(to)) {
    if (types().is_reference(to)) return bind_reference(e, to, at_);
    return dependent_node({e}, e.begin, e.end, types().is_dependent(to) ? std::nullopt : std::optional(Types::unqualified(to)));
  }
  if (types().is_reference(to)) return bind_reference(e, to, at_);
  e = overload_address(e, to, at_);
  if (!e.ok()) return e;
  QualType target = Types::unqualified(to);
  if (auto inv = closure_invoker(e.type(), target)) {
    Ex p = invoker_pointer(e, *inv);
    if (!p.ok() || types().canonical(p.type()) == types().canonical(target)) return p;
    return convert_node(p, ast::ConversionKind::qualification, target);  // [conv.fctptr]
  }
  if (auto selected = generic_invoker(e.type(), target, at_, unevaluated == 0)) {
    const auto function = define_generic_invoker(*selected, at_);
    Ex p = invoker_pointer(e, {function, selected->type}, selected->head);
    if (!p.ok() || types().canonical(p.type()) == types().canonical(target)) return p;
    return convert_node(p, ast::ConversionKind::qualification, target);  // [conv.fctptr]
  }
  if (types().is_array(target)) {
    if (auto r = string_init(target, e)) return *r;
    diag(at_, Diag::array_initializer);  // [dcl.init.general]/16.5: a list or a string literal
    return {NodeId::none, e.begin, e.end};
  }
  // A class object is copy-initialized from an expression of its own class: a glvalue through
  // the (trivial, implicit) copy constructor, a prvalue directly ([dcl.init.general]/17.6).
  if (types().is_class(target)) {
    if (!require_complete(target, at_) || !require_concrete_object(target, at_) ||
        !require_supported_virtual_layout(target, at_)) return {NodeId::none, e.begin, e.end};
    if (initializes(target, e) && !e.glvalue()) return e;  // the prvalue initializes it directly
    const ClassRec* cr = class_rec(types().class_of(target));
    // [over.match.copy]: from another class, a conversion function of the source can initialize
    // it. Converting constructors compete with them only where none is viable here (#1724).
    if (types().is_class(e.type()) && !initializes(target, e) && !base_depth(e.type(), target))
      if (auto choice = select_conversion(e, target, at_)) {
        const auto constructor = cr && (cr->user_ctors || !cr->inheriting_bases.empty())
                                     ? constructor_ics(std::span(&e, 1), target, Construction::copy)
                                                      : std::optional(Ics{});
        if (constructor && !constructor->viable) return call_conversion(e, *choice, to, at_, preserve_conversion_result);
        // Whether a converting constructor is viable is not known without deduction, as for a
        // class template specialization or one with constructor templates: one that initializes
        // the object without error is used, else the conversion function.
        if (!constructor) {
          if (converting_constructor_ics(e, target).viable)
            return construct(target, {e}, e.begin, e.end, Construction::copy);
          return call_conversion(e, *choice, to, at_, preserve_conversion_result);
        }
      }
    // A copy through a constructor that is not trivial, or one converting another type
    // ([class.conv.ctor]). An implicit copy constructor does not take a volatile object.
    if (cr && (cr->user_ctors || !cr->inheriting_bases.empty() || (initializes(target, e) && Types::is_volatile(types().canonical(e.type()))) || cr->copy_ctor != EntityId::none || cr->copy_deleted ||
               cr->defaulted_copy != CopyState::ordinary))
      return construct(target, {e}, e.begin, e.end, Construction::copy);
    if (!initializes(target, e)) {
      // A base class object copied from a derived class's ([dcl.init.general]/17.6.2): from its
      // base class subobject.
      if (base_depth(e.type(), target) && !Types::is_volatile(types().canonical(e.type()))) {
        if (!e.glvalue()) e = materialize(e, Types::unqualified(e.type()), false);
        Ex b = to_base(e, types().class_of(target), at_);
        if (!b.ok()) return b;
        return convert_node(b, ast::ConversionKind::lvalue_to_rvalue, target);
      }
      diag(at_, Diag::no_conversion, e.type(), to);
      return {NodeId::none, e.begin, e.end};
    }
    return convert_node(e, ast::ConversionKind::lvalue_to_rvalue, target);
  }
  // [over.match.conv]: a class object converts to a non-class type through a conversion function.
  if (types().is_class(e.type()))
    if (auto choice = select_conversion(e, target, at_)) return call_conversion(e, *choice, to, at_, preserve_conversion_result);
  if (types().is_pointer(target) && is_null_pointer_constant(e))
    return convert_node(e, ast::ConversionKind::null_pointer, target);
  const bool member_target = types().is_member_pointer(target);
  const bool data_member_target = member_target && !types().is_function(types().rec(target).inner);
  const bool wasm_pmf_target = w_->target.is_wasm() && member_target && !data_member_target;
  if (member_target && is_null_pointer_constant(e)) {
    if (data_member_target || wasm_pmf_target) return null_member_pointer_conversion(e, target);
    diag(at_, Diag::member_pointer_values);
    return {NodeId::none, e.begin, e.end};
  }
  e = rvalue(e);
  if (!e.ok()) return e;
  QualType from = e.type();
  if ((data_member_target || wasm_pmf_target) && types().is(from, Builtin::nullptr_t))
    return null_member_pointer_conversion(e, target);
  if (w_->target.is_wasm() && types().is(target, Builtin::bool_) && types().is_member_pointer(from) &&
      types().is_function(types().rec(from).inner))
    return convert_node(e, ast::ConversionKind::boolean, target);
  if ((member_target && types().is(from, Builtin::nullptr_t)) ||
      (types().is(target, Builtin::bool_) && types().is_member_pointer(from))) {
    diag(at_, Diag::member_pointer_values);
    return {NodeId::none, e.begin, e.end};
  }
  // A std::nullptr_t object's value is a null pointer constant too ([conv.ptr]/1).
  if (e.ok() && types().is_pointer(target) && types().is(Types::unqualified(from), Builtin::nullptr_t))
    return convert_node(e, ast::ConversionKind::null_pointer, target);
  // [dcl.enum]: an enumeration is initialized only from its own type; an unscoped one converts
  // to an integer or bool ([conv.integral], [conv.bool]).
  if (types().is_enum(target)) {
    if (e.ok() && types().canonical(Types::unqualified(from)) == types().canonical(target)) return e;
    if (e.ok()) diag(at_, Diag::no_conversion, from, to);
    return {NodeId::none, e.begin, e.end};
  }
  if (e.ok() && is_unscoped_enum(from) && types().is_arithmetic(target)) return arithmetic_conversion(e, target);
  if (types().is_void(from)) {
    diag(at_, Diag::void_value);
    return {NodeId::none, e.begin, e.end};
  }
  if (from == target || ((data_member_target || wasm_pmf_target) && same_unqualified(from, target))) return e;
  // [conv.mem]/2: base-to-derived pointer-to-member-function conversion on WebAssembly.
  if (wasm_pmf_target && types().is_member_pointer(from)) {
    const TypeRec fr = types().rec(from), tr = types().rec(target);
    if (types().canonical(fr.inner) == types().canonical(tr.inner) && is_complete(tr.member_owner)) {
      const EntityId derived_cls = types().class_of(tr.member_owner);
      const EntityId base_cls = types().class_of(fr.member_owner);
      int paths = 0;
      auto path = base_path(derived_cls, base_cls, paths);
      if (path) {
        if (!check_base_path(tr.member_owner, base_cls, path, paths, at_)) return {NodeId::none, e.begin, e.end};
        // [conv.mem]/2: B shall not be a virtual base class of D or a base of one.
        for (EntityId step = derived_cls; EntityId next : *path) {
          const ClassRec* r = class_rec(step);
          if (!r) break;
          const auto edge = std::ranges::find(r->bases, next, &BaseRec::cls);
          if (edge != r->bases.end() && edge->virtual_) {
            diag(at_, Diag::virtual_base_cast, Types::unqualified(fr.member_owner), Types::unqualified(tr.member_owner));
            return {NodeId::none, e.begin, e.end};
          }
          step = next;
        }
        for (std::size_t i = path->size(); i-- > 0;) {
          const EntityId direct_base = (*path)[i];
          const EntityId step_derived = i == 0 ? derived_cls : (*path)[i - 1];
          const QualType step_type = types().member_pointer(types().class_type(step_derived), tr.inner);
          const ExprInfo info{step_type, ValueCategory::prvalue, 0};
          e = node(ast::ImplicitConversion{info, ast::ConversionKind::base_to_derived, direct_base, at(e, e.begin)},
                   e.begin, e.end, info);
        }
        return e;
      }
    }
  }
  if (types().is_complex(target)) {
    if (same_unqualified(from, target)) return e;
    if (types().is_arithmetic(from)) {
      const QualType elem = types().complex_elem(target);
      Ex real_v = arithmetic_conversion(e, elem);
      if (!real_v.ok()) return real_v;
      return convert_node(real_v, ast::ConversionKind::real_to_complex, target);
    }
    diag(at_, Diag::no_conversion, from, to);
    return {NodeId::none, e.begin, e.end};
  }
  if (types().is_arithmetic(from) && types().is_arithmetic(target) &&
      (!types().is_floating(from) || !types().is_floating(target) ||
       ast::implicit_float_conversion(w_->target, *types().builtin_of(from), *types().builtin_of(target))))
    return arithmetic_conversion(e, target);
  if (types().is(target, Builtin::bool_) && (types().is_pointer(from) || types().is(from, Builtin::nullptr_t))) {
    if (types().is_pointer(from)) return convert_node(e, ast::ConversionKind::boolean, target);
  }
  if (types().is_pointer(from) && types().is_pointer(target) &&
      (qualification_convertible(from, target) || function_indirection_convertible(from, target)))
    return convert_node(e, ast::ConversionKind::qualification, target);
  if (types().is_pointer(from) && types().is_pointer(target) && pointer_convertible(from, target))
    return convert_node(e, ast::ConversionKind::pointer, target);
  // [conv.ptr]/3: a pointer to a derived class to one to its base class.
  if (types().is_pointer(from) && types().is_pointer(target) && types().is_class(types().pointee(from)) &&
      types().is_class(types().pointee(target)) && types().class_of(types().pointee(from)) != types().class_of(types().pointee(target)) &&
      cv_within(Types::cv(types().pointee(from)), Types::cv(types().pointee(target))) && is_complete(types().pointee(from))) {
    int paths = 0;
    if (base_path(types().class_of(types().pointee(from)), types().class_of(types().pointee(target)), paths)) {
      Ex b = to_base(e, types().class_of(types().pointee(target)), at_);
      if (!b.ok() || types().canonical(b.type()) == types().canonical(target)) return b;
      return convert_node(b, ast::ConversionKind::qualification, target);
    }
  }
  diag(at_, Diag::no_conversion, from, to);
  return {NodeId::none, e.begin, e.end};
}

auto Sema::cast_base_to_derived(Ex e, QualType target, bool pointer, u32 at_) -> std::optional<Ex> {
  QualType from = pointer ? types().pointee(e.type()) : e.type();
  QualType to = pointer ? types().pointee(target) : target;
  if (!types().is_class(from) || !types().is_class(to) || same_unqualified(from, to) ||
      !cv_within(object_cv(from), object_cv(to)) || !is_complete(to))
    return std::nullopt;
  EntityId d = types().class_of(to), b = types().class_of(from);
  int paths = 0;
  auto path = base_path(d, b, paths);
  if (!path) return std::nullopt;
  if (!check_base_path(to, b, path, paths, at_)) return Ex{NodeId::none, e.begin, e.end};
  // [expr.static.cast]/11: B is neither a virtual base of D nor a base of one.
  for (EntityId step = d; EntityId next : *path) {
    const ClassRec* r = class_rec(step);
    if (!r) break;
    const auto edge = std::ranges::find(r->bases, next, &BaseRec::cls);
    if (edge != r->bases.end() && edge->virtual_) {
      diag(at_, Diag::virtual_base_cast, Types::unqualified(from), Types::unqualified(to));
      return Ex{NodeId::none, e.begin, e.end};
    }
    step = next;
  }
  if (!require_supported_virtual_layout(to, at_)) return Ex{NodeId::none, e.begin, e.end};
  // Build the conversions in evaluation order, starting with B and undoing one edge at a time.
  for (std::size_t i = path->size(); i-- > 0;) {
    QualType result = target;
    if (i != 0) {
      QualType parent = types().add_cv(types().class_type((*path)[i - 1]), object_cv(to));
      result = pointer ? types().pointer(parent) : parent;
    }
    ExprInfo info{result, e.cat(), 0};
    e = node(ast::ImplicitConversion{info, ast::ConversionKind::base_to_derived, (*path)[i], at(e, e.begin)},
             e.begin, e.end, info);
  }
  return e;
}

auto Sema::conversion_sets(EntityId cls) -> std::vector<ConversionSet> {
  std::vector<ConversionSet> own;
  const ClassRec* record = class_rec(cls);
  if (!record) return own;
  for (const MemberDeclRec* m : member_functions(cls, ins().names.intern(lex::conversion_function_name))) {
    ConversionSet key;
    if (m->is_template) key.templ = m->entity;
    else key.type = types().canonical(types().rec(m->type).inner);
    auto same = std::ranges::find_if(own, [&](const ConversionSet& s) { return s.type == key.type && s.templ == key.templ; });
    if (same == own.end()) {
      key.owner = cls;
      same = own.insert(own.end(), std::move(key));
    }
    same->members.push_back(m);
  }
  // [class.member.lookup]/5-6: a set the class declares hides the bases' sets of that
  // conversion-function-id; the bases' sets merge as for any other name.
  const auto in_base_of = [&](const ConversionSet& inner, const ConversionSet& outer) {
    return inner.virtual_base != EntityId::none && inner.owner != outer.owner &&
           reaches_base(outer.owner, inner.virtual_base).value_or(false);
  };
  std::vector<ConversionSet> inherited;
  for (const BaseRec& b : record->bases) {
    for (ConversionSet& f : conversion_sets(b.cls)) {
      const auto hidden = std::ranges::any_of(own, [&](const ConversionSet& s) { return s.type == f.type && s.templ == f.templ; });
      if (hidden) continue;
      if (b.virtual_ && f.virtual_base == EntityId::none) f.virtual_base = b.cls;
      auto r = std::ranges::find_if(inherited, [&](const ConversionSet& s) { return s.type == f.type && s.templ == f.templ; });
      if (r == inherited.end()) {
        inherited.push_back(std::move(f));
        continue;
      }
      if (r->ambiguous) continue;
      if (f.ambiguous) {
        *r = std::move(f);
        continue;
      }
      const bool shared = r->owner == f.owner && r->virtual_base != EntityId::none && r->virtual_base == f.virtual_base;
      if (shared || in_base_of(f, *r)) continue;
      if (in_base_of(*r, f)) *r = std::move(f);
      else r->ambiguous = true;  // distinct subobjects: conversion functions are never static
    }
  }
  own.append_range(std::move(inherited));
  return own;
}

auto Sema::select_conversion(const Ex& e, QualType target, u32 at_, bool direct, Yield yield)
    -> std::optional<ConversionChoice> {
  if (!e.ok() || dependent(e) || types().is_dependent(target)) return std::nullopt;
  const QualType source = e.type();
  if (!types().is_class(source) || types().is_dependent(source) || !is_complete(source)) return std::nullopt;
  const EntityId cls = types().class_of(source);
  // [class.conv.fct]/9: conversion functions are inherited. [over.match.funcs.general]/4: an
  // inherited one's implicit object parameter is ranked as if it were a member of `cls`.
  struct Found {
    const MemberDeclRec* member;
    EntityId owner;
    bool ambiguous;
  };
  std::vector<Found> members;
  for (const ConversionSet& set : conversion_sets(cls))
    for (const MemberDeclRec* m : set.members) members.push_back({m, set.owner, set.ambiguous});
  if (members.empty()) return std::nullopt;
  const bool reference = types().is_reference(target);
  const QualType referee = reference ? types().rec(target).inner : target;
  const bool class_target = !reference && types().is_class(target);
  const Cv cv = object_cv(source);
  const bool rvalue = e.cat() != ValueCategory::lvalue;
  struct Viable {
    const MemberDeclRec* member;
    EntityId owner;
    bool ambiguous_lookup;
    std::vector<TemplateArg> args;
    const ast::DeclSema* pattern;
    QualType type;
    Ics object;
    Ics second;
  };
  std::deque<ast::DeclSema> patterns;
  std::vector<Viable> viable;
  Templates t = templates_for_use(at_);
  for (const auto& [m, owner, ambiguous_lookup] : members) {
    if (m->is_explicit && (!direct || class_target)) continue;
    QualType type = m->type;
    std::vector<TemplateArg> args;
    const ast::DeclSema* pattern = nullptr;
    if (m->is_template) {
      auto tmpl = q_->template_decl(m->entity);
      if (!tmpl) continue;
      const ast::DeclSema& td = patterns.emplace_back(*tmpl);
      auto targs = t.deduce_conversion(td, target);
      if (!targs) continue;
      if (td.constraints != ConstId::none) {  // [temp.deduct.general]/5
        std::vector<ast::TemplateParamSema> ps = ins().seqs.elements(td.template_params);
        auto nf = t.substitute_for_satisfaction(td.constraints, Bindings::of(ps.empty() ? 0 : ps[0].depth, *targs));
        auto sat = nf ? q_->satisfied(*nf) : std::optional<bool>(false);
        if (sat && !*sat) continue;
      }
      auto st = t.specialization_type(td, *targs);
      if (!st) continue;
      type = *st;
      args = std::move(*targs);
      pattern = &td;
    } else if (m->ineligible || !trailing_constraints_satisfied(m->constraints)) {
      continue;
    }
    const TypeRec fn = types().rec(type);
    const Ics object = implicit_object_rank(fn, cv, rvalue);
    if (!object.viable) continue;
    const ExprInfo result = result_info(fn.inner);
    Ics second;
    if (reference) {
      // [over.match.ref]/1.1: cv1 T is reference-compatible with the result's cv2 T2
      // ([dcl.init.ref]/4); the binding of the result ranks the candidates ([over.match.best]/2.2).
      if ((result.category == ValueCategory::lvalue) != (yield == Yield::lvalue)) continue;
      const bool compatible = array_reference_compatible(result.type, referee) ||
                              ((same_unqualified(result.type, referee) || base_depth(result.type, referee) ||
                                types().function_pointer_conversion(result.type, referee)) &&
                               cv_within(object_cv(result.type), object_cv(referee)));
      if (compatible) second = ics({e.id, e.begin, e.end, result}, target);
    } else if (class_target) {
      if (same_unqualified(result.type, target)) {
        second = {true, 0, 0};
      } else if (int d = base_depth(result.type, target)) {
        second = {true, 2, 0};
        second.base_depth = d;
      }
    } else if (!types().is_class(result.type)) {  // a standard conversion sequence only
      second = ics({e.id, e.begin, e.end, result}, target);
    }
    if (!second.viable) continue;
    // [over.match.conv]/1.1: an explicit one yields the target type, up to a qualification
    // conversion (an exact-match standard conversion sequence).
    if (m->is_explicit && second.rank != 0) continue;
    viable.push_back({m, owner, ambiguous_lookup, std::move(args), pattern, type, object, second});
  }
  if (viable.empty()) return std::nullopt;
  // [over.match.best.general]/2: the implicit object parameter's conversion, then the second
  // standard conversion sequence (/2.2), then a non-template over a template specialization,
  // then the more specialized template (/2.5, [temp.deduct.partial]/3.2), then the more
  // constrained (/2.6, [temp.func.order]/6).
  auto better = [&](const Viable& a, const Viable& b) {
    if (better_ics(b.object, a.object)) return false;
    if (better_ics(a.object, b.object)) return true;
    if (better_ics(b.second, a.second)) return false;
    if (better_ics(a.second, b.second)) return true;
    if (!a.pattern != !b.pattern) return !a.pattern;
    const QualType ra = types().canonical(types().rec(a.type).inner);
    const QualType rb = types().canonical(types().rec(b.type).inner);
    if (!a.pattern) {
      const ConstId ca = a.member->constraints, cb = b.member->constraints;
      if ((ca == ConstId::none && cb == ConstId::none) || !same_parameter_types(a.type, b.type) || ra != rb) return false;
      return t.subsumes(ca, cb) && !t.subsumes(cb, ca);
    }
    auto [a12, a21] = t.conversion_ordering(*a.pattern, *b.pattern);
    if (a12 != a21) return a12;
    if (!a12 || !equivalent_for_constraints(*a.pattern, *b.pattern) ||
        types().canonical(types().rec(a.pattern->type).inner) != types().canonical(types().rec(b.pattern->type).inner))
      return false;
    const ConstId ca = a.pattern->constraints, cb = b.pattern->constraints;
    return template_at_least_as_constrained(t, ca, cb) && !template_at_least_as_constrained(t, cb, ca);
  };
  std::optional<std::size_t> best;
  for (std::size_t i = 0; i < viable.size(); ++i) {
    bool wins = true;
    for (std::size_t j = 0; j < viable.size() && wins; ++j)
      if (i != j) wins = better(viable[i], viable[j]);
    if (wins) best = i;
  }
  if (!best) return ConversionChoice{.member = nullptr, .args = {}, .ambiguous = true};
  Viable& chosen = viable[*best];
  return ConversionChoice{.member = chosen.member, .args = std::move(chosen.args), .ambiguous = false,
                          .owner = chosen.owner, .ambiguous_lookup = chosen.ambiguous_lookup, .second = chosen.second,
                          .result = types().rec(chosen.type).inner};
}

auto Sema::conversion_function_ics(const ConversionChoice& choice) -> Ics {
  // An ambiguous sequence is still viable ([over.best.ics]/10).
  if (choice.ambiguous || choice.ambiguous_lookup) return {true, Ics::user_defined};
  Ics ics = choice.second;
  ics.result_rank = u8(ics.rank);
  ics.rank = Ics::user_defined;
  ics.conversion_function = choice.member->entity;
  ics.conversion_result = choice.result;
  if (choice.member->is_template) ics.conversion_arguments = ins().intern_seq(std::span<const TemplateArg>(choice.args));
  return ics;
}

// `__builtin_coro_done(p)`, `__builtin_coro_resume(p)`, `__builtin_coro_destroy(p)` and
// `__builtin_coro_promise(p, alignment, from_promise)` (docs/EXTENSIONS.md), which libycxx's
// `coroutine_handle` calls: they read the frame header ycxx shares with GCC and Clang
// (`ast::coroutine_frame_header`), so a handle drives a frame whichever compiler made it. The
// frame is any pointer, converted to `void*`; the call carries the header offset it reads, or the
// promise's signed offset, as a `ptrdiff_t` literal. None is a constant expression.
auto Sema::builtin_coro_call(lex::BuiltinFunction function, std::vector<Ex> args, u32 begin, u32 end) -> Ex {
  using enum lex::BuiltinFunction;
  const Ex invalid{NodeId::none, begin, end};
  const QualType void_pointer = types().pointer(builtin(Builtin::void_));
  const QualType result = function == coro_done      ? builtin(Builtin::bool_)
                          : function == coro_promise ? void_pointer
                                                     : builtin(Builtin::void_);
  if (!builtin_arity(function == coro_promise ? 3 : 1, args.size(), begin) ||
      std::ranges::any_of(args, [](const Ex& arg) { return !arg.ok(); }))
    return invalid;
  if (any_dependent(args)) return dependent_node(args, begin, end, result);
  const Ex frame = convert(args.front(), void_pointer, args.front().begin);
  if (!frame.ok()) return invalid;
  const ast::CoroutineFrameHeader header = ast::coroutine_frame_header(w_->target);
  std::int64_t offset = std::int64_t(function == coro_destroy ? header.destroy_offset : header.resume_offset);
  if (function == coro_promise) {
    const Ex alignment = convert(args[1], builtin(w_->target.size_type), args[1].begin);
    const Ex from_promise = convert(args[2], builtin(Builtin::bool_), args[2].begin);
    if (!alignment.ok() || !from_promise.ok()) return invalid;
    const auto a = constant_probe_value(alignment, /*runtime_invariant=*/true);
    const auto f = constant_probe_value(from_promise, /*runtime_invariant=*/true);
    if (!a || !f || !ins().values.is<ast::VInt>(*a) || !ins().values.is<ast::VInt>(*f) ||
        ast::int_bits(ins(), *a).hi != 0) {
      diag(begin, Diag::builtin_coro_promise_constant);
      return invalid;
    }
    // Every alignment is a power of two ([basic.align]/4). GCC and Clang accept other values and
    // compute different offsets from them (docs/compatibility.toml), so ycxx rejects them.
    const u64 align = ast::int_bits(ins(), *a).lo;
    if (!std::has_single_bit(align)) {
      diag(args[1].begin, Diag::builtin_coro_promise_alignment);
      return invalid;
    }
    offset = std::int64_t(ast::coroutine_promise_offset(w_->target, align));
    if (ast::int_bits(ins(), *f).lo != 0) offset = -offset;
  }
  const QualType difference = builtin(w_->target.ptrdiff_type);
  const Ex at_offset = literal(difference, w_->values.integer(difference, ast::Bits128{u64(offset), offset < 0 ? ~u64{0} : 0}), ValueCategory::prvalue, begin, end);
  const Child children[] = {at(frame, begin), at(at_offset, begin)};
  const ast::BuiltinOp op = function == coro_done     ? ast::BuiltinOp::coro_done
                            : function == coro_resume ? ast::BuiltinOp::coro_resume
                            : function == coro_destroy ? ast::BuiltinOp::coro_destroy
                                                       : ast::BuiltinOp::coro_promise;
  const ExprInfo info{result, ValueCategory::prvalue, 0};
  return node(ast::BuiltinCall{info, op, b_->list(children)}, begin, end, info);
}

// `__builtin_clear_padding(p)` (docs/EXTENSIONS.md): sets to zero each bit of `*p` that is not a
// value bit of its type, as GCC 16 and Clang 23 do. The bits are known here from the layout, so
// the call carries them as runs of bytes, each with the mask of the bits it clears.
auto Sema::builtin_clear_padding(std::span<const Ex> args, u32 begin, u32 end) -> Ex {
  const Ex invalid{NodeId::none, begin, end};
  const QualType result = builtin(Builtin::void_);
  if (!builtin_arity(1, args.size(), begin) || !args.front().ok()) return invalid;
  if (dependent(args.front())) return dependent_node({args.front()}, begin, end, result);
  const Ex pointer = rvalue(args.front());
  if (!pointer.ok()) return invalid;
  const QualType type = types().canonical(pointer.type());
  const QualType object = types().is_pointer(type) ? types().canonical(types().rec(type).inner) : type;
  const auto reject = [&] {
    diag(args.front().begin, Diag::builtin_clear_padding_operand, pointer.type());
    return invalid;
  };
  if (!types().is_pointer(type) || Types::is_const(object) || !types().is_object(object) || !is_complete(object))
    return reject();
  const QualType element = Types::unqualified(types().canonical(types().innermost_array_element(object)));
  if (types().is_class(element)) {
    const ClassRec* record = class_rec(types().class_of(element));
    const auto copyable = record ? record->trivially_copyable(compatibility()) : std::nullopt;
    if (!copyable || !*copyable) return reject();
  }
  const auto size = layout_of(object, false);
  const auto align = layout_of(object, true);
  std::vector<u8> value(size.value_or(0), 0);
  if (!size || !align || !value_bits(object, 0, value)) {
    diag(begin, Diag::builtin_clear_padding_layout, object);
    return invalid;
  }
  const QualType size_type = builtin(w_->target.size_type);
  const auto constant = [&](u64 n) { return at(literal(size_type, w_->values.integer(size_type, n), ValueCategory::prvalue, begin, end), begin); };
  std::vector<Child> children{at(pointer, begin), constant(*align)};
  for (u64 i = 0; i < value.size();) {
    const u8 clear = u8(~value[i]);
    u64 n = 1;
    while (i + n < value.size() && u8(~value[i + n]) == clear) ++n;
    if (clear != 0) {
      children.push_back(constant(i));
      children.push_back(constant(n));
      children.push_back(constant(clear));
    }
    i += n;
  }
  const ExprInfo info{result, ValueCategory::prvalue, 0};
  return node(ast::BuiltinCall{info, ast::BuiltinOp::clear_padding, b_->list(children)}, begin, end, info);
}

// `__builtin_return_address(n)` and `__builtin_frame_address(n)` (docs/EXTENSIONS.md): a `void*`
// read from the frame records, `n` frames above the calling function's own. The level is an
// argument converted to `unsigned int` as for a parameter, a floating one included, and must then
// be a constant expression, as GCC 16 and Clang 23 take it. Clang refuses a level above 65535 and
// GCC accepts any; ycxx refuses one in every mode, as each level is a load in the code
// (compatibility.toml `frame-address-level`). The call is not a constant expression; constant
// evaluation reports it ([expr.const]).
auto Sema::builtin_frame_query(const lex::BuiltinFunctionInfo& b, std::span<const Ex> args, u32 begin, u32 end) -> Ex {
  const Ex invalid{NodeId::none, begin, end};
  const QualType result = types().pointer(builtin(Builtin::void_));
  const NameId name = ins().names.intern(b.name);
  if (!builtin_arity(1, args.size(), begin) || !args.front().ok()) return invalid;
  if (dependent(args.front())) return dependent_node({args.front()}, begin, end, result);
  const QualType unsigned_int = builtin(Builtin::unsigned_int);
  const Ex level = convert(args.front(), unsigned_int, args.front().begin);
  if (!level.ok()) return invalid;
  const auto value = constant_probe_value(level, /*runtime_invariant=*/true);
  if (!value || !ins().values.is<ast::VInt>(*value)) {
    diag(level.begin, Diag::builtin_frame_level, name);
    return invalid;
  }
  const ast::Bits128 bits = ast::int_bits(ins(), *value);
  if (bits.hi != 0 || bits.lo > 65535) {
    diag(level.begin, Diag::builtin_frame_level_range, name, u64(bits.lo));
    return invalid;
  }
  const Ex literal_level = literal(unsigned_int, w_->values.integer(unsigned_int, bits.lo), ValueCategory::prvalue,
                                   level.begin, level.end);
  const ExprInfo info{result, ValueCategory::prvalue, 0};
  const auto op = b.function == lex::BuiltinFunction::return_address ? ast::BuiltinOp::return_address
                                                                     : ast::BuiltinOp::frame_address;
  return node(ast::BuiltinCall{info, op, b_->list({at(literal_level, begin)})}, begin, end, info);
}

// Marks in `value` the value bits of an object of type `type` at byte `offset`: a union's
// members' together, a class's subobjects' and bit-fields', an array's elements', and each
// scalar's but the x87 format's six bytes of tail ([basic.types.general]/4).
bool Sema::value_bits(QualType type, u64 offset, std::vector<u8>& value) {
  Types& ts = types();
  type = Types::unqualified(ts.canonical(type));
  const auto size = layout_of(type, false);
  if (!size || offset + *size > value.size()) return false;
  const auto mark = [&](u64 from, u64 bytes) {
    for (u64 i = 0; i < bytes; ++i) value[from + i] = 0xff;
  };
  if (ts.is_array(type)) {
    const QualType element = ts.canonical(ts.rec(type).inner);
    const auto element_size = layout_of(element, false);
    if (!element_size || *element_size == 0) return false;
    for (u64 at = 0; at < *size; at += *element_size)
      if (!value_bits(element, offset + at, value)) return false;
    return true;
  }
  if (!ts.is_class(type)) {
    if (ts.is_floating(type) && ast::float_format(ins(), w_->target, type) == ast::FloatFormat::x87_extended) {
      mark(offset, 10);
      return true;
    }
    mark(offset, *size);
    return true;
  }
  const EntityId cls = ts.class_of(type);
  const ClassRec* record = class_rec(cls);
  const auto layout = class_layout(cls);
  if (!record || !record->defined || !layout || layout->offsets.size() != record->fields.size() ||
      layout->base_offsets.size() != record->bases.size())
    return false;
  for (std::size_t i = 0; i < record->bases.size(); ++i) {
    if (record->bases[i].virtual_) return false;
    if (!value_bits(ts.class_type(record->bases[i].cls), offset + layout->base_offsets[i], value)) return false;
  }
  for (std::size_t i = 0; i < record->fields.size(); ++i) {
    const FieldRec& field = record->fields[i];
    const u64 at = offset + layout->offsets[i];
    if (unnamed_bit_field(field)) continue;  // not a member: its bits are padding ([class.bit])
    if (const ast::BitField bits = i < layout->bit_fields.size() ? layout->bit_fields[i] : ast::BitField{}) {
      // The bits past the width of a wide bit-field's type are padding ([class.bit]/1).
      const auto field_size = layout_of(field.type, false);
      if (!field_size) return false;
      const u64 width = std::min<u64>(bits.width, *field_size * 8);
      for (u32 k = 0; k < width; ++k) {
        const u64 bit = u64(bits.shift) + k;
        if (at + bit / 8 >= value.size()) return false;
        value[at + bit / 8] |= u8(1u << (bit % 8));
      }
      continue;
    }
    if (ts.is_reference(field.type)) {
      mark(at, w_->target.pointer_size);
      continue;
    }
    if (field.no_unique_address && ts.is_class(field.type)) {
      const auto empty = class_is_empty(ts.class_of(field.type));
      if (!empty) return false;
      if (*empty) continue;
    }
    if (!value_bits(field.type, at, value)) return false;
  }
  return true;
}

}  // namespace ycxx::sema
