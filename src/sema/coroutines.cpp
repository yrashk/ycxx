// Module implementation unit for ycxx.sema: coroutines ([dcl.fct.def.coroutine], [expr.await],
// [stmt.return.coroutine]; docs/design/coroutines.md). A function becomes a coroutine at its first
// `co_await` or `co_return`; its body then becomes a `CoroutineBody` whose parts are ordinary
// analysed trees, so code generation does no lookup.
module ycxx.sema;

import std;
import ycxx.ast;
import ycxx.engine;
import ycxx.lex;

namespace ycxx::sema {

auto Sema::begin_coroutine(u32 at_, lex::Tk keyword) -> bool {
  if (coroutine_) return !coroutine_->failed;
  // Outside a function body, or in a default argument, nothing becomes a coroutine. A lambda's
  // body is one wherever the lambda appears: at namespace scope or in a class member's
  // initializer too.
  const bool lambda_body = coroutine_function && coroutine_function->lambda;
  if (!lambda_body && (!in_function_body || current_function == EntityId::none)) {
    diag(at_, Diag::coroutine_outside_function, keyword);
    return false;
  }
  coroutine_.emplace();
  CoroutineState& c = *coroutine_;
  c.first = at_;
  c.failed = true;
  // A body analysed without a `coroutine_function`, or one with a function parameter pack's
  // elements as parameters (#2685), is not a coroutine ycxx can define.
  if (!coroutine_function || coroutine_function->packs) {
    diag(at_, Diag::not_supported, keyword);
    return false;
  }
  const CoroutineFunction& f = *coroutine_function;
  bool ok = true;
  if (f.variadic) {  // [dcl.fct.def.coroutine]/1
    diag(at_, Diag::coroutine_variadic);
    ok = false;
  }
  if (f.flags & (decl_flag::constexpr_ | decl_flag::consteval_)) {  // [dcl.constexpr]/3
    diag(at_, Diag::coroutine_constexpr, f.flags & decl_flag::consteval_ ? lex::Tk::kw_consteval : lex::Tk::kw_constexpr);
    ok = false;
  }
  if (f.flags & (decl_flag::constructor | decl_flag::destructor)) {  // [class.ctor.general]/5, [class.dtor]/16
    diag(at_, Diag::coroutine_special);
    ok = false;
  }
  if (f.main) {  // [basic.start.main]/3
    diag(at_, Diag::coroutine_main);
    ok = false;
  }
  if (deduces_return()) {  // [dcl.spec.auto.general]/11
    diag(at_, Diag::coroutine_deduced);
    ok = false;
  }
  if (first_return_) {  // [stmt.return]/1: diagnosed at the return statement
    diag(*first_return_, Diag::coroutine_return);
    ok = false;
  }
  if (!ok) return false;
  // [dcl.fct.def.coroutine]/3: std::coroutine_traits<R, P1, ..., Pn>::promise_type, with the
  // object parameter's type first for an implicit object member function and for a lambda's
  // non-static function call operator ([dcl.fct.def.coroutine]/4).
  std::vector<QualType> signature{return_type()};
  if (f.lambda) {
    if (f.self) signature.push_back(types().lvalue_ref(types().pointee(*f.self)));
  } else if (this_type) {
    const QualType object = types().pointee(*this_type);
    const auto fn = types().rec(w_->entities.rec(current_function).type);
    signature.push_back(fn.fn_ref == ast::RefQual::rvalue ? types().rvalue_ref(object) : types().lvalue_ref(object));
  }
  signature.insert(signature.end(), f.param_types.begin(), f.param_types.end());
  // In a template's definition, a signature that depends on a template parameter leaves the
  // coroutine to each instantiation ([temp.res], docs/design/coroutines.md, D1.10).
  if (in_template_definition() &&
      std::ranges::any_of(signature, [&](QualType t) { return types().is_dependent(t); })) {
    c.dependent = true;
    c.failed = false;
    return true;
  }
  const auto traits = std_class_template("coroutine_traits");
  if (!traits) {
    diag(at_, Diag::coroutine_traits_missing);
    return false;
  }
  std::vector<TemplateArg> args;
  for (const QualType t : signature) args.push_back(templates().type_arg(t));
  const auto holder = class_template_id(*traits, args, at_);
  if (!holder) return false;
  if (!types().is_class(*holder) || !require_complete(*holder, at_)) return false;
  const auto promise = member_type(types().class_of(*holder), ins().names.intern("promise_type"));
  if (!promise) {
    diag(at_, Diag::coroutine_promise_missing, return_type());
    return false;
  }
  if (!types().is_class(*promise)) {
    diag(at_, Diag::coroutine_promise_not_class, *promise);
    return false;
  }
  if (!require_complete(*promise, at_)) return false;
  c.promise_type = Types::unqualified(*promise);
  c.promise = declare_local(no_name(), c.promise_type, 0, at_, false);
  c.failed = false;
  return true;
}

auto Sema::lambda_coroutine_function(std::vector<u32> params, std::span<const QualType> types_, bool variadic,
                                     bool packs) -> CoroutineFunction {
  const LambdaFrame& fr = lambdas_.back();
  return {.variadic = variadic,
          .packs = packs,
          .params = std::move(params),
          .param_types = {types_.begin(), types_.end()},
          .lambda = true,
          .self = fr.static_ ? std::nullopt : std::optional{fr.this_type}};
}

void Sema::note_return(u32 at_) {
  if (coroutine_) diag(at_, Diag::coroutine_return);
  else if (!first_return_) first_return_ = at_;
}

auto Sema::promise_call(std::string_view name, std::vector<Ex> args, u32 begin, u32 end) -> Ex {
  const Ex promise = local_ref(coroutine_->promise, begin, end);
  const Ex callee = member(promise, false, ins().names.intern(name), end, begin, begin);
  if (!callee.ok()) return {NodeId::none, begin, end};
  return call(callee, std::move(args), end, end);
}

auto Sema::build_await(Ex a, ast::AwaitKind kind, u32 begin, u32 end, std::array<Ex, 4>* parts_out) -> Ex {
  const Ex invalid{NodeId::none, begin, end};
  if (!a.ok()) return invalid;
  // [expr.await]/3.3: `o` is `operator co_await(a)` when overload resolution selects one (a
  // member or a non-member); with no viable function, `a` itself.
  Ex o = a;
  if (const auto selected = overloaded(" co_await", {a}, begin, end, begin)) {
    if (!selected->ok()) return invalid;
    o = *selected;
  }
  // [expr.await]/3: a prvalue `o` is materialized; `e` is an lvalue referring to the result.
  if (o.cat() == ValueCategory::prvalue) {
    o = materialize(o, o.type(), false);
    if (!o.ok()) return invalid;
  }
  const u32 awaiter = declare_local(no_name(), types().lvalue_ref(o.type()), 0, begin, false);
  const auto e = [&] { return local_ref(awaiter, begin, end); };
  const auto call_member = [&](std::string_view name, std::vector<Ex> args) -> Ex {
    const Ex callee = member(e(), false, ins().names.intern(name), end, begin, begin);
    if (!callee.ok()) return invalid;
    return call(callee, std::move(args), end, end);
  };
  const Ex ready = [&] {
    const Ex r = call_member("await_ready", {});
    return r.ok() ? to_bool(r, begin) : r;
  }();
  // h: a std::coroutine_handle<P> referring to the coroutine ([expr.await]/3), made from the
  // frame's address as GCC and Clang make it. It is no call of the program's: from_promise is not
  // noexcept ([coroutine.handle.con]), and a final await calling it would be potentially-throwing.
  const auto handle_template = std_class_template("coroutine_handle");
  if (!handle_template) {
    diag(begin, Diag::coroutine_handle_missing);
    return invalid;
  }
  const TemplateArg promise_arg = templates().type_arg(coroutine_->promise_type);
  const auto handle = class_template_id(*handle_template, std::span(&promise_arg, 1), begin);
  if (!handle || !types().is_class(*handle) || !require_complete(*handle, begin)) return invalid;
  const NameId from_address_name = ins().names.intern("from_address");
  const auto from_address = class_member(types().class_of(*handle), from_address_name, begin, end, begin);
  if (!from_address || !from_address->ok()) {
    diag(begin, Diag::no_member, from_address_name, *handle);
    return invalid;
  }
  const ExprInfo frame_info{types().pointer(builtin(Builtin::void_)), ValueCategory::prvalue, 0};
  const Ex h = call(*from_address, {node(ast::CoroFramePtr{frame_info}, begin, end, frame_info)}, end, end);
  Ex suspend = h.ok() ? call_member("await_suspend", {h}) : invalid;
  ast::SuspendKind suspend_kind = ast::SuspendKind::void_;
  if (suspend.ok()) {
    // [expr.await]/3: a prvalue of type void, bool or std::coroutine_handle<Z>.
    const QualType t = types().canonical(suspend.type());
    const auto handle_of = [&](QualType c) {
      if (!types().is_class(c)) return false;
      const EntityId templ = w_->entities.rec(types().class_of(c)).templ;
      return templ != EntityId::none && templ == handle_template->entity;
    };
    if (suspend.cat() != ValueCategory::prvalue) {
      diag(begin, Diag::coroutine_await_suspend, suspend.type());
      suspend = invalid;
    } else if (types().is_void(t)) {
    } else if (types().is(Types::unqualified(t), Builtin::bool_)) {
      suspend_kind = ast::SuspendKind::bool_;
    } else if (handle_of(Types::unqualified(t))) {
      // `await-suspend.resume()` resumes by address ([coroutine.handle.export.import]).
      suspend_kind = ast::SuspendKind::handle;
      const Ex address = member(suspend, false, ins().names.intern("address"), end, begin, begin);
      suspend = address.ok() ? call(address, {}, end, end) : invalid;
    } else {
      diag(begin, Diag::coroutine_await_suspend, suspend.type());
      suspend = invalid;
    }
  }
  const Ex resume = call_member("await_resume", {});
  if (!ready.ok() || !suspend.ok() || !resume.ok()) return invalid;
  last_await_at = begin;
  last_await_keyword = kind == ast::AwaitKind::yield ? lex::Tk::kw_co_yield : lex::Tk::kw_co_await;
  if (parts_out) *parts_out = {o, ready, suspend, resume};
  const ExprInfo info{resume.type(), resume.cat(), 0};
  const Child parts[] = {at(o, begin), at(ready, begin), at(suspend, begin), at(resume, begin)};
  return node(ast::CoAwait{info, awaiter, kind, suspend_kind, b_->list(parts)}, begin, end, info);
}

auto Sema::co_await_expr(Ex operand, u32 begin, u32 end) -> Ex {
  const Ex invalid{NodeId::none, begin, end};
  // [expr.await]/2: a suspension context.
  if (unevaluated > 0) {
    diag(begin, Diag::coroutine_unevaluated, lex::Tk::kw_co_await);
    return invalid;
  }
  if (handler_depth > 0) {
    diag(begin, Diag::coroutine_in_handler, lex::Tk::kw_co_await);
    return invalid;
  }
  if (!begin_coroutine(begin, lex::Tk::kw_co_await) || !operand.ok()) return invalid;
  if (coroutine_->dependent || dependent(operand)) return dependent_node({operand}, begin, end);
  // [expr.await]/3.2: `a` is `promise.await_transform(operand)` when the promise's class has a
  // member named await_transform, found by class member lookup.
  Ex a = operand;
  if (find_member(types().class_of(coroutine_->promise_type), ins().names.intern("await_transform"))) {
    a = promise_call("await_transform", {operand}, begin, end);
    if (!a.ok()) return invalid;
  }
  return build_await(a, ast::AwaitKind::plain, begin, end);
}

auto Sema::co_yield_expr(Ex operand, u32 begin, u32 end) -> Ex {
  const Ex invalid{NodeId::none, begin, end};
  // [expr.yield]/1: a yield-expression appears only in a suspension context ([expr.await]/2).
  if (unevaluated > 0) {
    diag(begin, Diag::coroutine_unevaluated, lex::Tk::kw_co_yield);
    return invalid;
  }
  if (handler_depth > 0) {
    diag(begin, Diag::coroutine_in_handler, lex::Tk::kw_co_yield);
    return invalid;
  }
  if (!begin_coroutine(begin, lex::Tk::kw_co_yield) || !operand.ok()) return invalid;
  if (coroutine_->dependent || dependent(operand)) return dependent_node({operand}, begin, end);
  // [expr.yield]/1: `co_await promise.yield_value(operand)`, without await_transform
  // ([expr.await]/3.2).
  const Ex yielded = promise_call("yield_value", {operand}, begin, end);
  return yielded.ok() ? build_await(yielded, ast::AwaitKind::yield, begin, end) : invalid;
}

auto Sema::co_return_stmt(std::optional<Ex> operand, u32 begin, u32 end) -> Ex {
  const Ex invalid{NodeId::none, begin, end};
  if (handler_depth > 0) {  // the replacement body's handler cannot reach final-suspend
  }
  if (!begin_coroutine(begin, lex::Tk::kw_co_return)) return invalid;
  if (operand && !operand->ok()) return invalid;
  // In a template's definition, analysed again at each instantiation.
  if (coroutine_->dependent || (operand && dependent(*operand))) {
    const Ex deferred = operand ? dependent_node({*operand}, begin, end) : dependent_node(std::span<const Ex>{}, begin, end);
    return node(ast::ExprStmt{at(deferred, begin)}, begin, end);
  }
  // [stmt.return.coroutine]/2: `co_return;` and `co_return e;` for a void `e` call return_void;
  // otherwise `promise.return_value(e)`.
  Child first{};
  Ex call_;
  if (!operand || (!is_braced(*operand) && types().is_void(operand->type()))) {
    if (operand) first = at(discarded(*operand), begin);
    call_ = promise_call("return_void", {}, begin, end);
  } else {
    call_ = promise_call("return_value", {apply_implicit_move(*operand)}, begin, end);
  }
  if (!call_.ok()) return invalid;
  return node(ast::CoReturn{first, at(discarded(call_), begin)}, begin, end);
}

auto Sema::finish_coroutine(Ex body, u32 end) -> Ex {
  if (!coroutine_) return body;
  const CoroutineState c = *coroutine_;
  const Ex invalid{NodeId::none, c.first, end};
  if (c.failed || !body.ok()) return invalid;
  // A template's definition keeps its written body; each instantiation is a coroutine of its own.
  if (in_template_definition()) return body;
  const u32 at_ = c.first;
  const CoroutineFunction& f = *coroutine_function;
  const EntityId promise_class = types().class_of(c.promise_type);
  bool ok = true;
  // [stmt.return.coroutine]/3: return_void and return_value are not both declared.
  const bool returns_void = find_member(promise_class, ins().names.intern("return_void")).has_value();
  if (returns_void && find_member(promise_class, ins().names.intern("return_value"))) {
    diag(at_, Diag::coroutine_return_both, c.promise_type);
    ok = false;
  }

  // p_i: the original parameters, with the object parameter first ([dcl.fct.def.coroutine]/4).
  std::vector<Ex> originals, copies_q;
  std::optional<Ex> object;
  if (f.lambda) {
    // A lambda's closure object: `*this` of its function call operator.
    if (f.self) {
      const ExprInfo self_info{*f.self, ValueCategory::prvalue, 0};
      object = unary(ast::UnaryOp::deref, node(ast::This{self_info}, at_, at_, self_info), at_, at_, at_);
    }
  } else if (this_type) {
    object = unary(ast::UnaryOp::deref, this_expr(at_, at_), at_, at_, at_);
  }
  // Clang passes a lambda's closure to neither the promise's constructor nor its allocation
  // function (docs/compatibility.toml, coroutine-lambda-promise-arguments).
  if (object && !(f.lambda && compatibility() == ast::Compatibility::clang)) {
    originals.push_back(*object);
    copies_q.push_back(*object);
  }
  // /13: a copy of each parameter, direct-initialized from an xvalue referring to it. A
  // reference's copy is bound to the same object: the parameter itself serves.
  std::vector<Child> copies;
  for (std::size_t i = 0; i < f.params.size(); ++i) {
    const u32 param = f.params[i];
    const QualType t = local(param).type;
    const ExprInfo info{types().is_reference(t) ? types().referee(t) : t, ValueCategory::lvalue, 0};
    originals.push_back(node(ast::CoroParam{info, param}, at_, at_, info));
    copies_q.push_back(local_ref(param, at_, at_));
    if (types().is_reference(t)) continue;
    const u32 copy = declare_local(no_name(), Types::unqualified(t), 0, at_, false);
    const Ex source = convert_node(originals.back(), ast::ConversionKind::qualification, t, ValueCategory::xvalue);
    const Ex init = types().is_class(t) ? construct(Types::unqualified(t), {source}, at_, at_) : convert(source, t, at_);
    if (!init.ok()) {
      ok = false;
      continue;
    }
    const EntityId dtor = destructor_of(t);
    const Ex var = node(ast::LocalVar{copy, at(init, at_), dtor}, at_, at_);
    set_local_decl(copy, var.id);
    copies.push_back(at(var, at_));
  }

  // /5: the promise, constructed from q_1 ... q_n when a constructor is viable, else default-
  // initialized. GCC and Clang also initialize an aggregate from them (docs/compatibility.toml).
  Ex promise_init;
  if (!copies_q.empty()) {
    const std::size_t mark = diags_->size();
    if (has_user_ctors(c.promise_type)) promise_init = construct(c.promise_type, copies_q, at_, at_);
    else if (compatibility() != ast::Compatibility::spec && can_parenthesize_aggregate(c.promise_type, copies_q, true))
      promise_init = construct(c.promise_type, copies_q, at_, at_, Construction::direct_paren_aggregate);
    if (!promise_init.ok()) drop_failures(mark);
  }
  if (!promise_init.ok()) promise_init = default_init(c.promise_type, at_, at_);
  if (!promise_init.ok()) return invalid;
  const Ex promise_var = node(ast::LocalVar{c.promise, at(promise_init, at_), destructor_of(c.promise_type)}, at_, at_);
  set_local_decl(c.promise, promise_var.id);

  // /9: the allocation function, found in the promise's scope first. /10: when that scope
  // declares get_return_object_on_allocation_failure, the allocation reports failure by
  // returning null, and a global one is `::operator new(size_t, std::nothrow_t)`.
  const QualType size_type = builtin(w_->target.size_type);
  const ExprInfo size_info{size_type, ValueCategory::prvalue, 0};
  const Ex size = node(ast::CoroFrameSize{size_info}, at_, at_, size_info);
  Ex allocation;
  const NameId new_name = ins().names.intern(allocation_name(AllocationFunction::allocate));
  const NameId failure_name = ins().names.intern("get_return_object_on_allocation_failure");
  const bool reports_failure = find_member(promise_class, failure_name).has_value();
  if (find_member(promise_class, new_name)) {
    const auto callee = class_member(promise_class, new_name, at_, at_, at_);
    if (callee && callee->ok()) {
      // Appended one at a time: GCC 16.2 at -O3 reports a false -Warray-bounds in libycxx's
      // range insert here (docs/LESSONS.md, Release warnings).
      std::vector<Ex> args{size};
      for (const Ex& original : originals) args.push_back(original);
      const std::size_t mark = diags_->size();
      allocation = call(*callee, std::move(args), at_, at_);
      if (!allocation.ok()) {
        drop_failures(mark);
        allocation = call(*callee, {size}, at_, at_);
      }
    }
  } else if (reports_failure) {
    const Ex nothrow = std_nothrow(at_);
    if (nothrow.ok())
      allocation = placement_allocation_call(allocation_name(AllocationFunction::allocate), size, std::span(&nothrow, 1), at_);
    else
      diag(at_, Diag::coroutine_nothrow_missing);
  } else {
    allocation = usual_allocation_call(size, at_);
  }
  if (!allocation.ok()) ok = false;

  // /10: the allocation function used then has a non-throwing exception specification. When it
  // returns null, the coroutine returns T::get_return_object_on_allocation_failure() at once.
  const QualType result = return_type();
  Ex failure;
  if (reports_failure && allocation.ok() && !dependent(allocation)) {
    const auto selected = as<ast::Call>(allocation);
    if (!selected || selected->function == EntityId::none ||
        !types().rec(w_->entities.rec(selected->function).type).fn_noexcept) {
      diag(at_, Diag::coroutine_allocation_throwing, c.promise_type);
    } else if (const auto callee = class_member(promise_class, failure_name, at_, at_, at_); callee && callee->ok()) {
      failure = call(*callee, {}, at_, at_);
      if (failure.ok() && dependent(failure)) {
      } else if (failure.ok() && types().is_void(result)) {
        failure = discarded(failure);
      } else if (failure.ok()) {
        failure = types().is_reference(result) ? bind_reference(failure, result, at_) : init_return(failure, result);
      }
    }
    if (!failure.ok()) ok = false;
  }

  // /12: the deallocation function: in the promise's scope first; the one taking a size when
  // both usual forms are found.
  const QualType void_pointer = types().pointer(builtin(Builtin::void_));
  const ExprInfo frame_info{void_pointer, ValueCategory::prvalue, 0};
  const Ex frame = node(ast::CoroFramePtr{frame_info}, at_, at_, frame_info);
  Ex deallocation;
  const NameId delete_name = ins().names.intern(allocation_name(AllocationFunction::deallocate));
  if (const auto found = find_member(promise_class, delete_name)) {
    bool unsized = false, sized = false;
    for (const MemberDeclRec* m : member_functions(found->owner, delete_name)) {
      const auto params = types().rec(m->type).params;
      if (m->is_template || params.empty() || types().canonical(params[0]) != types().canonical(void_pointer)) continue;
      if (params.size() == 1) unsized = true;
      else if (params.size() == 2 && types().canonical(params[1]) == types().canonical(size_type)) sized = true;
    }
    const auto callee = class_member(promise_class, delete_name, at_, at_, at_);
    if (!unsized && !sized) {
      diag(at_, Diag::coroutine_deallocation, c.promise_type);
    } else if (callee && callee->ok()) {
      std::vector<Ex> args{frame};
      if (sized) args.push_back(size);
      deallocation = call(*callee, std::move(args), at_, at_);
    }
  } else {
    const auto d = w_->allocation_function(AllocationFunction::deallocate_sized);
    q_->use_allocation_function(d.entity);
    const ExprInfo fn_info{d.type, ValueCategory::lvalue, 0};
    const Ex callee = node(ast::DeclRef{fn_info, d.entity}, at_, at_, fn_info);
    const ExprInfo call_info{types().rec(d.type).inner, ValueCategory::prvalue, 0};
    const Child args[] = {at(frame, at_), at(size, at_)};
    deallocation = node(ast::Call{call_info, d.entity, at(callee, at_), b_->list(args)}, at_, at_, call_info);
  }
  if (!deallocation.ok()) ok = false;

  // /7: get_return_object() initializes the result object directly when it has the return
  // type; otherwise it is kept and converted, as an rvalue, after the first suspension, as GCC
  // and Clang do (docs/compatibility.toml).
  Ex gro = promise_call("get_return_object", {}, at_, at_);
  Ex conversion;
  if (gro.ok()) {
    if (types().is_void(result)) {
      gro = discarded(gro);
    } else if (gro.cat() == ValueCategory::prvalue &&
               types().canonical(Types::unqualified(gro.type())) == types().canonical(Types::unqualified(result))) {
    } else if (types().is_void(gro.type())) {
      diag(at_, Diag::return_missing_value);
      gro = {};
    } else {
      const QualType kept = Types::unqualified(types().is_reference(gro.type()) ? types().referee(gro.type()) : gro.type());
      const u32 stored = declare_local(no_name(), kept, 0, at_, false);
      const Ex init = types().is_class(kept) ? construct(kept, {gro}, at_, at_) : convert(gro, kept, at_);
      if (init.ok()) {
        const Ex var = node(ast::LocalVar{stored, at(init, at_), destructor_of(kept)}, at_, at_);
        set_local_decl(stored, var.id);
        gro = var;
        const Ex rvalue_ref = convert_node(local_ref(stored, at_, at_), ast::ConversionKind::qualification, kept,
                                           ValueCategory::xvalue);
        conversion = types().is_reference(result) ? bind_reference(rvalue_ref, result, at_)
                                                  : init_return(rvalue_ref, result);
        if (!conversion.ok()) gro = {};
      } else {
        gro = {};
      }
    }
  }
  if (!gro.ok()) ok = false;

  // The initial and final await expressions; /15: the final one is not potentially-throwing.
  const auto suspend_await = [&](std::string_view name, ast::AwaitKind kind, std::array<Ex, 4>* parts_out) {
    const Ex o = promise_call(name, {}, at_, at_);
    return o.ok() ? build_await(o, kind, at_, at_, parts_out) : o;
  };
  const Ex initial = suspend_await("initial_suspend", ast::AwaitKind::initial, nullptr);
  std::array<Ex, 4> final_parts;
  const Ex final_ = suspend_await("final_suspend", ast::AwaitKind::final_, &final_parts);
  if (final_.ok() && std::ranges::any_of(final_parts, [&](const Ex& e) { return operand_throwing(e, true) == Throwing::yes; })) {
    diag(at_, Diag::coroutine_final_throwing);
    ok = false;
  }
  const Ex unhandled = promise_call("unhandled_exception", {}, at_, at_);
  if (!initial.ok() || !final_.ok() || !unhandled.ok() || !ok) return invalid;

  Child parts[std::to_underlying(ast::CoroutinePart::count)] = {};
  const auto put = [&](ast::CoroutinePart p, const Ex& e) { parts[std::to_underlying(p)] = e.ok() ? at(e, at_) : Child{}; };
  put(ast::CoroutinePart::allocation, allocation);
  put(ast::CoroutinePart::allocation_failure, failure);
  put(ast::CoroutinePart::deallocation, discarded(deallocation));
  put(ast::CoroutinePart::promise, promise_var);
  put(ast::CoroutinePart::get_return_object, gro);
  put(ast::CoroutinePart::conversion, conversion);
  put(ast::CoroutinePart::initial, discarded(initial));
  put(ast::CoroutinePart::body, body);
  put(ast::CoroutinePart::unhandled, discarded(unhandled));
  put(ast::CoroutinePart::final_, discarded(final_));
  if (returns_void) {
    const Ex fall = promise_call("return_void", {}, end, end);
    if (!fall.ok()) return invalid;
    put(ast::CoroutinePart::return_void, discarded(fall));
  }
  return node(ast::CoroutineBody{c.promise, b_->list(copies), b_->list(parts)}, body.begin, body.end);
}

}  // namespace ycxx::sema
