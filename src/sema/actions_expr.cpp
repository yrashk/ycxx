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

// [dcl.init.list]/7.1–7.3 for a conversion from `a` to `b`, one of them floating.
bool Sema::narrows_floating(const Ex& from, Builtin a, Builtin b) {
  if (ast::is_integral(b)) return true;  // /7.1: floating to integer (bool is an integer type)
  auto v = constant_of ? constant_of(from) : std::nullopt;
  if (ast::is_floating(a)) {
    // /7.2: to a type of lesser rank, unless the source is constant and either its converted
    // value is finite and did not overflow, or the values before and after are not finite.
    if (ast::float_rank_compare(w_->target, b, a) >= 0) return false;
    const ast::FloatFormat fa = w_->target[a].format, fb = w_->target[b].format;
    if (!v || !ins().values.is<ast::VFloat>(*v) || !ast::native_values(fa) || !ast::native_values(fb)) return true;
    const fp::Bits x = ast::fp_bits(ins().values.get<ast::VFloat>(*v).bits);
    const fp::Bits y = fp::convert(ast::fp_format(fb), ast::fp_format(fa), x).bits;
    return fp::is_finite(fp::classify(ast::fp_format(fa), x)) != fp::is_finite(fp::classify(ast::fp_format(fb), y));
  }
  // /7.3: an integer to a floating type, unless the source is constant and its value converts
  // back unchanged: its significant bits fit the type's precision (the exponent range of every
  // supported format covers 128-bit integers).
  if (!v || !ins().values.is<ast::VInt>(*v)) return true;
  IntShape sa = shape(w_->target, a);
  if (a == Builtin::bool_) sa = {1, false};
  ast::Bits128 x = ast::wrap(ast::int_bits(ins(), *v), sa.bits, sa.is_signed);
  ast::Bits128 magnitude = sa.is_signed && ast::is_negative(x) ? ast::wide::neg(x) : x;
  if (ast::wide::is_zero(magnitude)) return false;
  u32 significant = ast::wide::bit_width(magnitude) - ast::wide::countr_zero(magnitude);
  return significant > ast::shape_of(w_->target[b].format).precision;
}

// [lex.fcon]: the lexer rounded a `long double` literal to each extended format a target can
// give that type; an infinity there is out of range.
auto Sema::float_literal(const lex::Literal& lit, u32 begin, u32 end) -> Ex {
  using enum lex::FloatSuffix;
  const lex::FloatSuffix suffix = lit.float_suffix;
  Builtin k = Builtin::double_;
  switch (suffix) {
    case none: break;
    case f: k = Builtin::float_; break;
    case l: k = Builtin::long_double; break;
    case f16: k = Builtin::float16; break;
    case f32: k = Builtin::float32; break;
    case f64: k = Builtin::float64; break;
    case f128: k = Builtin::float128; break;
    case bf16: k = Builtin::bfloat16; break;
  }
  const ast::FloatFormat want = suffix == f || suffix == f32 ? ast::FloatFormat::binary32 : ast::FloatFormat::binary64;
  const ast::FloatFormat format = w_->target[k].format;
  const bool extended = suffix == l && (format == ast::FloatFormat::x87_extended || format == ast::FloatFormat::binary128);
  if ((!ast::is_standard_floating(k) && !ast::supports_extended_float(k, compatibility())) ||
      (!extended && format != want)) {
    diag(begin, Diag::extended_float_not_supported);
    return {NodeId::none, begin, end};
  }
  const auto encoding = format == ast::FloatFormat::x87_extended ? lit.x87 : lit.binary128;
  const ast::Bits128 bits = extended ? ast::Bits128{encoding[0], encoding[1]} : ast::Bits128{lit.value, 0};
  const bool overflow = extended ? fp::classify(ast::fp_format(format), ast::fp_bits(bits)) == fp::Class::infinity : lit.overflow;
  const QualType t = builtin(k);
  const auto report_range_warning = [&](Diag kind, Diag help) {
    engine::Diagnostic diagnostic{diagnostic_location(begin), diag_id(kind), {arg(t)}};
    diagnostic.notes.push_back({{}, diag_id(help), {}, true});
    emit_diagnostic(std::move(diagnostic));
  };
  if (suffix == l && overflow) report_range_warning(Diag::float_literal_out_of_range, Diag::float_overflow_help);
  if (lit.nonzero_float_spelling && bits.lo == 0 && bits.hi == 0) {
    if (compatibility() == ast::Compatibility::gcc)
      report_range_warning(Diag::float_literal_underflow_gcc, Diag::float_underflow_help);
    if (compatibility() == ast::Compatibility::clang)
      report_range_warning(Diag::float_literal_underflow_clang, Diag::float_underflow_help);
  }
  return literal(t, ast::float_value(ins(), w_->target, t, bits), ValueCategory::prvalue, begin, end);
}

auto Sema::exact_conversion_call(Ex object, QualType target, u32 at_, bool allow_explicit) -> std::optional<Ex> {
  const EntityId cls = types().class_of(object.type());
  const NameId name = ins().names.intern(lex::conversion_function_name);
  const ClassRec* record = class_rec(cls);
  if (!record || !record->bases.empty()) return std::nullopt;
  auto candidates = member_functions(cls, name);
  const bool lvalue = object.cat() == ValueCategory::lvalue;
  // [over.match.conv]: explicit results must match these value types up to qualification.
  // Keep the existing conservative handling of pointer qualification and reference results
  // that name the target type.
  const bool scalar_value_target = types().is_arithmetic(target) || types().is_enum(target) ||
                                   types().is(target, Builtin::nullptr_t);
  std::erase_if(candidates, [&](const MemberDeclRec* candidate) {
    if (!allow_explicit && candidate->is_explicit) return true;
    const TypeRec fn = types().rec(candidate->type);
    if (scalar_value_target && candidate->is_explicit) {
      const QualType result = types().is_reference(fn.inner) ? types().referee(fn.inner) : fn.inner;
      if (!same_unqualified(result, target)) return true;
    }
    if (!cv_within(Types::cv(object.type()), fn.fn_cv)) return true;
    if (fn.fn_ref == ast::RefQual::rvalue) return lvalue;
    return fn.fn_ref == ast::RefQual::lvalue && !lvalue && fn.fn_cv != Cv::const_;
  });
  // [over.ics.rank]: for an rvalue, an rvalue reference beats an lvalue
  // reference to the same cv-qualified type.
  auto better_object = [&](const TypeRec& first, const TypeRec& second) {
    return !lvalue && first.fn_cv == second.fn_cv &&
           first.fn_ref == ast::RefQual::rvalue && second.fn_ref == ast::RefQual::lvalue;
  };
  const MemberDeclRec* selected = nullptr;
  for (const MemberDeclRec* candidate : candidates) {
    const TypeRec fn = types().rec(candidate->type);
    if (types().is_reference(fn.inner)) return std::nullopt;
    if (!same_unqualified(fn.inner, target)) continue;
    if (selected) {
      const TypeRec previous = types().rec(selected->type);
      if (better_object(previous, fn)) continue;
      if (!better_object(fn, previous)) return std::nullopt;
    }
    selected = candidate;
  }
  if (!selected) return std::nullopt;
  // An exact result wins a tie on the implicit object. Leave sets with
  // different viable object parameter types to general conversion ranking.
  const TypeRec selected_fn = types().rec(selected->type);
  for (const MemberDeclRec* candidate : candidates) {
    const TypeRec fn = types().rec(candidate->type);
    if ((fn.fn_cv != selected_fn.fn_cv || fn.fn_ref != selected_fn.fn_ref) &&
        !better_object(selected_fn, fn)) return std::nullopt;
  }
  Ex callee = bind_members(cls, {selected}, object, false, object.begin, object.end, at_);
  return member_call(callee, {}, object.end, at_);
}

auto Sema::static_cast_to(Ex e, QualType to, u32 at_, bool named_static_cast) -> Ex {
  if (!e.ok()) return e;
  // [temp.dep.expr]/3: a cast to a dependent type is type-dependent, so an operator that takes
  // it as an operand also finds candidates by ADL at instantiation ([temp.dep.candidate]).
  if (dependent(e) || types().is_dependent(to))
    return dependent_node({e}, e.begin, e.end, types().is_dependent(to) ? std::nullopt : std::optional(Types::unqualified(to)),
                          ValueCategory::prvalue, types().is_dependent(to) ? expr_flag::type_dependent : u8(0));
  if (address_set(e)) return convert(e, to, at_);  // [over.over]: a cast supplies a target type
  QualType target = Types::unqualified(to);
  if (types().is_void(target)) {
    if (!e.glvalue() && (!require_concrete_call_result(e.type(), e.begin) || !check_destructor_access(e.type(), e.begin)))
      return {NodeId::none, e.begin, e.end};
    // The operand is a discarded-value expression: a class prvalue denotes a temporary object,
    // destroyed with the full-expression ([expr.static.cast]/6, [expr.context]/2).
    if (!e.glvalue() && types().is_class(e.type())) e = discarded(e);
    return convert_node(discard_gcc_reinterpretation(e), ast::ConversionKind::to_void, target);  // /6
  }
  if (types().is_reference(to)) {
    const TypeRec ref = types().rec(to);
    if (ref.rvalue_ref && e.cat() == ValueCategory::lvalue && types().is_object(ref.inner)) {
      if (auto cast = cast_lvalue_to_xvalue(e, to, ref.inner, at_)) return *cast;
    }
    const auto downcast_category = ref.rvalue_ref ? ValueCategory::xvalue : ValueCategory::lvalue;
    if (named_static_cast && e.cat() == downcast_category) {
      if (auto cast = cast_base_to_derived(e, ref.inner, /*pointer=*/false, at_)) return *cast;
    }
    return bind_reference(e, to, at_, false, ReferenceInit::direct);
  }
  // [expr.static.cast]: a cast to a class can directly initialize it with an explicit constructor.
  if (types().is_class(target) && has_user_ctors(target)) return construct(target, {e}, e.begin, e.end);
  if (types().is_class(target) || types().is_array(target)) return convert(e, to, at_);
  if (named_static_cast && types().is_class(e.type()))
    if (auto cast = exact_conversion_call(e, target, at_, /*allow_explicit=*/true)) return *cast;
  // The conversion function's implicit object is the operand itself, not a copy of it: one
  // that cannot bind it is no candidate on a copy either.
  if (types().is_class(e.type())) {
    if (auto choice = select_conversion(e, target, at_, /*direct=*/true)) return call_conversion(e, *choice, to, at_);
    const ClassRec* source = class_rec(types().class_of(e.type()));
    if (source && !source->closure) return convert(e, to, at_);
  }
  Ex v = rvalue(e);
  if (!v.ok()) return v;
  QualType from = Types::unqualified(v.type());
  if (named_static_cast && types().is_pointer(from) && types().is_pointer(target)) {
    if (auto cast = cast_base_to_derived(v, target, /*pointer=*/true, at_)) return *cast;
  }
  // [expr.static.cast]: a conversion to an enumeration without a fixed underlying type
  // retains the original integral value for the constant evaluator's range check.
  const EnumRec* target_enum = types().is_enum(target) ? enum_rec(types().enum_of(target)) : nullptr;
  if (types().is_enum(target) && types().is_floating(from)) {
    QualType u = underlying_of(target);
    auto c = target_enum && target_enum->fixed && constant_of ? constant_of(v) : std::nullopt;
    if (c && w_->values.rec(*c).kind == ValueKind::floating && types().builtin_of(u)) {
      double x = std::trunc(w_->values.rec(*c).real);
      IntShape sh = shape(w_->target, *types().builtin_of(u));
      double top = std::ldexp(1.0, int(sh.is_signed ? sh.bits - 1 : sh.bits));
      if (sh.is_signed ? x >= -top && x < top : x > -1 && x < top)
        return literal(target, w_->values.integer(u, sh.is_signed ? u64(i64(x)) : u64(x)), ValueCategory::prvalue, v.begin, v.end);
    }
    // An underlying `bool` is reached by [conv.fpint]'s truncation too, through int, not by
    // [conv.bool].
    Ex i = types().is(u, Builtin::bool_) ? arithmetic_conversion(arithmetic_conversion(v, builtin(Builtin::int_)), u)
                                         : arithmetic_conversion(v, u);
    return convert_node(i, ast::ConversionKind::integral, target);
  }
  if (types().is_enum(target) && (types().is_integral(from) || types().is_enum(from))) {
    if (types().canonical(from) == types().canonical(target)) return v;
    if (auto lit = as<ast::Literal>(v); lit && target_enum && target_enum->fixed)
      return literal(target, w_->values.integer(underlying_of(target), ast::int_bits(ins(), lit->value)), ValueCategory::prvalue,
                     v.begin, v.end);
    return convert_node(v, ast::ConversionKind::integral, target);
  }
  if (is_scoped_enum(from) && types().is_arithmetic(target)) {
    if (types().is_floating(target)) v = arithmetic_conversion(v, underlying_of(from));
    return arithmetic_conversion(v, target);
  }
  // /14: a pointer to cv void to a pointer to an object type at least as cv-qualified.
  if (types().is_pointer(from) && types().is_pointer(target) && types().is_void(types().pointee(from)) &&
      types().is_object(types().pointee(target)) && cv_within(object_cv(types().pointee(from)), object_cv(types().pointee(target))))
    return convert_node(v, ast::ConversionKind::pointer, target);
  // [expr.static.cast]: explicitly converting between floating types may lower the rank.
  if (types().is_value_floating(from) && types().is_value_floating(target) &&
      !ast::implicit_float_conversion(w_->target, *types().builtin_of(from), *types().builtin_of(target)))
    return arithmetic_conversion(v, target);
  Ex converted = convert(v, to, at_);
  // An explicit cast to the field's declared type produces a new prvalue without its width.
  if (converted.ok() && converted.info.bit_width)
    return convert_node(converted, ast::ConversionKind::integral, converted.type());
  return converted;
}

auto Sema::dynamic_cast_to(Ex e, QualType to, u32 begin, u32 end) -> Ex {
  const Ex fail{NodeId::none, begin, end};
  if (!e.ok()) return fail;
  // [temp.dep.expr]/3, [temp.res.general]/6: with a dependent operand or target type, the cast is
  // checked when the template is instantiated. Its type is the target's ([expr.dynamic.cast]/1).
  if (dependent(e) || types().is_dependent(to)) {
    const TypeRec written = types().rec(to);
    const bool lvalue_reference = written.kind == TypeKind::reference && !written.rvalue_ref;
    const ValueCategory category = written.kind != TypeKind::reference ? ValueCategory::prvalue :
        lvalue_reference ? ValueCategory::lvalue : ValueCategory::xvalue;
    const QualType type = written.kind == TypeKind::reference ? written.inner : Types::unqualified(types().canonical(to));
    return dependent_node({e}, begin, end, types().is_dependent(to) ? std::nullopt : std::optional(type), category,
                          types().is_dependent(to) ? expr_flag::type_dependent : u8(0));
  }
  const QualType target = Types::unqualified(types().canonical(to));
  if (types().is_pointer(target) && types().is_void(types().pointee(target)))
    return dynamic_cast_to_void(e, to, begin, end);
  const bool pointer = types().is_pointer(target);
  const bool reference = types().is_reference(target);
  const QualType destination = pointer ? types().pointee(target) : types().referee(target);
  if ((!pointer && !reference) || !types().is_class(destination)) {
    diag(begin, Diag::dynamic_cast_target, to);
    return fail;
  }
  if (!require_complete(destination, begin)) return fail;
  const auto from = e.type();
  // Diagnose non-pointers before rvalue conversion can need a class layout.
  const bool valid_operand = pointer ? types().is_pointer(from) || types().is_array(from)
      : types().is_class(from) && e.glvalue() && (types().rec(target).rvalue_ref || e.cat() == ValueCategory::lvalue);
  if (!valid_operand) {
    diag(begin, Diag::dynamic_cast_operand, from);
    return fail;
  }
  if (pointer) {
    if (types().is_array(from) && !e.glvalue()) e = materialize(e, from, false);
    // A direct, nonvolatile constexpr pointer can supply its constant value
    // in either evaluation mode. Do not speculate on calls or indirect reads.
    if (unevaluated == 0 && e.glvalue() && types().is_pointer(from) && object_cv(from) == Cv::const_) {
      Ex name = e;
      while (auto paren = as<ast::Paren>(name)) name.id = paren->operand.id;
      std::optional<ConstId> value;
      if (auto local = as<ast::LocalRef>(name)) value = local_values_[local->local];
      if (auto decl = as<ast::DeclRef>(name); decl && !decl->reference) value = q_->constant_value(decl->entity);
      if (value && ins().values.is<ast::VNullptr>(*value))
        e = literal(Types::unqualified(types().canonical(from)), *value, ValueCategory::prvalue, e.begin, e.end);
    }
    e = rvalue(e);
  }
  if (!e.ok()) return fail;
  const QualType source = pointer ? types().pointee(e.type()) : e.type();
  if (!types().is_class(source)) {
    diag(begin, Diag::dynamic_cast_operand, from);
    return fail;
  }
  if (!require_complete(source, begin)) return fail;
  if (!cv_within(object_cv(source), object_cv(destination))) {
    diag(begin, Diag::no_conversion, from, target);
    return fail;
  }
  const EntityId src = types().class_of(source);
  const EntityId dst = types().class_of(destination);
  int paths = 0;
  const auto base = src != dst ? base_path(src, dst, paths) : std::nullopt;
  if (src == dst || base) {
    if (pointer) return convert(e, target, begin);
    if (!check_enclosing_locals(e)) return fail;
    const bool rvalue_reference = types().rec(target).rvalue_ref;
    if (base) e = to_base(e, dst, begin, /*binding_lvalue_reference=*/!rvalue_reference);
    if (!e.ok()) return e;
    const auto category = rvalue_reference ? ValueCategory::xvalue : ValueCategory::lvalue;
    return convert_node(e, ast::ConversionKind::qualification, destination, category);
  }
  const auto* record = class_rec(src);
  if (!record || !record->polymorphic) {
    diag(begin, Diag::dynamic_cast_polymorphic, source);
    return fail;
  }
  if (!q_->rtti_enabled()) {
    diag(begin, Diag::rtti_disabled, lex::Tk::kw_dynamic_cast);
    return fail;
  }
  if (!w_->target.supports(ast::NativeOperation::peer_typed_dynamic_cast)) {
    diag(begin, Diag::not_supported, lex::Tk::kw_dynamic_cast);
    return fail;
  }
  if (reference && !check_enclosing_locals(e)) return fail;
  // The final unit checks the classes' RTTI before lowering a runtime cast. In a constant
  // expression the null path of a pointer cast can finish without consulting any RTTI.
  if (unevaluated == 0) q_->use_typed_dynamic_cast();
  const std::int8_t hint = dynamic_cast_hint(dst, src);
  if (pointer) {
    const ExprInfo info{target, ValueCategory::prvalue, 0};
    return node(ast::DynamicCastPointer{info, type_info_entity(*w_, src), type_info_entity(*w_, dst),
                                        dynamic_cast_runtime(*w_), hint, at(e, begin)}, begin, end, info);
  }
  // /9: the cast of the operand's address; a null result throws std::bad_cast.
  const ExprInfo address{types().pointer(e.type()), ValueCategory::prvalue, 0};
  const Ex operand = node(ast::Unary{address, ast::UnaryOp::address_of, at(e, begin)}, e.begin, e.end, address);
  const ExprInfo cast_info{types().pointer(destination), ValueCategory::prvalue, 0};
  const Ex cast = node(ast::DynamicCastPointer{cast_info, type_info_entity(*w_, src), type_info_entity(*w_, dst),
                                               dynamic_cast_runtime(*w_), hint, at(operand, begin)},
                       begin, end, cast_info);
  const bool rvalue_reference = types().rec(target).rvalue_ref;
  const ExprInfo info{destination, rvalue_reference ? ValueCategory::xvalue : ValueCategory::lvalue, 0};
  return node(ast::DynamicCastReference{info, bad_cast_runtime(*w_), at(cast, begin)}, begin, end, info);
}

// Itanium C++ ABI §2.9.7: the `src2dst` hint of `__dynamic_cast`. The offset of the source
// subobject when it is a unique public nonvirtual base of the target along primary bases (offset
// zero), -2 when it is not a base of the target, and -1 (no hint) otherwise. Any of them is a valid
// argument when the hint is weaker than the facts, -1 always.
std::int8_t Sema::dynamic_cast_hint(EntityId target, EntityId source) {
  int paths = 0;
  const auto path = base_path(target, source, paths);
  if (!path) return -2;
  bool primary = paths == 1;
  EntityId cls = target;
  for (EntityId step : *path) {
    const ClassRec* record = class_rec(cls);
    if (!record) return -1;
    const auto base = std::ranges::find(record->bases, step, &BaseRec::cls);
    if (base == record->bases.end()) return -1;
    if (base->virtual_ || base->access != ast::Access::public_ || base != record->bases.begin()) primary = false;
    cls = step;
  }
  return primary ? 0 : -1;
}

auto Sema::dynamic_cast_to_void(Ex e, QualType to, u32 begin, u32 end) -> Ex {
  const Ex fail{NodeId::none, begin, end};
  if (!e.ok()) return fail;
  const QualType target = Types::unqualified(types().canonical(to));
  if (dependent(e) || types().is_dependent(to) || !types().is_pointer(target) ||
      !types().is_void(types().pointee(target))) {
    diag(begin, Diag::not_supported, lex::Tk::kw_dynamic_cast);
    return fail;
  }
  const QualType from = e.type();
  if (!types().is_pointer(from) || !types().is_class(types().pointee(from))) {
    diag(begin, Diag::dynamic_cast_void_operand);
    return fail;
  }
  const QualType source = types().pointee(from);
  if (!require_complete(source, begin)) return fail;
  const EntityId cls = types().class_of(source);
  const ClassRec* record = classes().find(cls);
  if (!record || !record->polymorphic) {
    diag(begin, Diag::dynamic_cast_void_operand);
    return fail;
  }
  if (!cv_within(object_cv(source), object_cv(types().pointee(target)))) {
    diag(begin, Diag::no_conversion, from, target);
    return fail;
  }
  // Reuse the root classifications for the Linux peer ABI. Accessing the address point
  // establishes no other object layout or virtual emission support.
  const auto& entity = w_->entities.rec(cls);
  if (w_->target.triple != ast::x86_64_linux.triple || entity.linkage != ast::Linkage::external ||
      record->has_explicit_alignment() || q_->class_layout_uncertain(cls) ||
      (record->peer_virtual_layout != PeerVirtualLayout::root && !q_->peer_pure_dispatch(cls))) {
    diag(begin, Diag::not_supported, lex::Tk::kw_dynamic_cast);
    return fail;
  }
  e = rvalue(e);
  if (!e.ok()) return fail;
  const ExprInfo info{target, ValueCategory::prvalue, 0};
  return node(ast::DynamicCastVoid{info, at(e, begin)}, begin, end, info);
}

auto Sema::typeid_result(u32 at_) -> std::optional<QualType> {
  const auto std_scope = scope_member(global_scope(), ins().names.intern("std"), false);
  const auto found = std_scope && std_scope->ns ? scope_member(*std_scope, ins().names.intern("type_info"), false)
                                                : std::nullopt;
  if (!found || !found->type || !types().is_class(*found->type)) {
    diag(at_, Diag::typeid_requires_typeinfo);
    return std::nullopt;
  }
  return types().add_cv(Types::unqualified(types().canonical(*found->type)), Cv::const_);
}

EntityId Sema::type_info_object(QualType t, QualType type_info) {
  t = Types::unqualified(types().canonical(t));
  if (types().is_class(t)) return type_info_entity(*w_, types().class_of(t));
  // Itanium C++ ABI §2.9.2: the runtime defines the descriptors of the fundamental types and of
  // pointers to them and to their const versions.
  const auto runtime = [&](QualType fundamental, std::string_view prefix) {
    const auto builtin_type = types().builtin_of(fundamental);
    const auto code = builtin_type ? ast::itanium_builtin_code(*builtin_type) : std::nullopt;
    if (!code) return EntityId::none;
    const std::string name = std::format("_ZTI{}{}", prefix, *code);
    return w_->entities.entity({EntityKind::variable, ins().names.intern(name), builtin(Builtin::unsigned_char),
                                LangLinkage::c, ast::Linkage::external, {}, EntityId::none});
  };
  if (const EntityId e = runtime(t, ""); e != EntityId::none) return e;
  const TypeRec rec = types().rec(t);
  if (rec.kind == TypeKind::pointer) {
    const QualType pointee = types().canonical(rec.inner);
    const Cv cv = ast::cv_of(pointee);
    if (cv == Cv::none || cv == Cv::const_)
      if (const EntityId e = runtime(Types::unqualified(pointee), cv == Cv::const_ ? "PK" : "P"); e != EntityId::none)
        return e;
  }
  // §2.9.5: the other descriptors are emitted with vague linkage by each unit that names them.
  // A pointer's `__incomplete_mask` and a member pointer's `__incomplete_class_mask` mark an
  // incomplete class or array of unknown bound along the pointee chain, where GCC 16.2 and Clang
  // 23 disagree on the flags and binding (docs/compatibility.toml): ycxx does not describe those
  // yet (#3846).
  const auto incomplete = [&](this auto&& self, QualType u) -> bool {
    u = types().canonical(u);
    if (types().is_class(u)) return !is_complete(u);
    const TypeRec r = types().rec(u);
    switch (r.kind) {
      case TypeKind::array: return r.bound_value == ConstId::none || self(r.inner);
      case TypeKind::pointer: return self(r.inner);
      case TypeKind::member_pointer: return self(r.member_owner) || self(r.inner);
      default: return false;
    }
  };
  // The descriptor a pointer or member pointer descriptor names, used with it.
  const auto named = [&](QualType u) {
    const EntityId e = type_info_object(u, type_info);
    if (e != EntityId::none) q_->use_type_info(e, type_info);
    return e;
  };
  switch (rec.kind) {
    case TypeKind::enum_: break;
    case TypeKind::array:
      if (incomplete(rec.inner)) return EntityId::none;
      break;
    case TypeKind::function:
      // A function type with a cv-qualifier-seq or ref-qualifier is the member type of a pointer
      // to member function, whose descriptors GCC and Clang describe differently (#3846).
      if (rec.fn_cv != Cv::none || rec.fn_ref != ast::RefQual::none) return EntityId::none;
      break;
    case TypeKind::pointer: {
      const QualType pointee = Types::unqualified(types().canonical(rec.inner));
      if (incomplete(pointee)) return EntityId::none;
      // §2.9.5: a pointer to a noexcept function sets `__noexcept_mask` and names the descriptor
      // of the function type without it.
      QualType described = pointee;
      if (types().is_function(pointee) && types().rec(pointee).fn_noexcept) {
        const TypeRec f = types().rec(pointee);
        described = types().function(f.inner, f.params, f.variadic, f.linkage, f.fn_cv, f.fn_ref);
      }
      if (named(described) == EntityId::none) return EntityId::none;
      break;
    }
    case TypeKind::member_pointer: {
      // A pointer to member function's descriptor is #3846's.
      if (types().is_function(rec.inner) || incomplete(t)) return EntityId::none;
      if (named(Types::unqualified(types().canonical(rec.inner))) == EntityId::none ||
          named(types().canonical(rec.member_owner)) == EntityId::none)
        return EntityId::none;
      break;
    }
    default: return EntityId::none;
  }
  return compound_type_info_entity(*w_, t);
}

auto Sema::typeid_static(QualType t, QualType result, u32 begin, u32 end) -> Ex {
  const EntityId object = type_info_object(t, Types::unqualified(result));
  if (object == EntityId::none) {
    diag(begin, Diag::typeid_type_not_supported, t);
    return {NodeId::none, begin, end};
  }
  q_->use_type_info(object, Types::unqualified(result));
  const ExprInfo info{result, ValueCategory::lvalue, 0};
  return node(ast::TypeidStatic{info, object}, begin, end, info);
}

auto Sema::typeid_of_type(QualType t, u32 begin, u32 end) -> Ex {
  const Ex fail{NodeId::none, begin, end};
  if (!q_->rtti_enabled()) {
    diag(begin, Diag::rtti_disabled, lex::Tk::kw_typeid);
    return fail;
  }
  const auto result = typeid_result(begin);
  if (!result) return fail;
  if (types().is_dependent(t)) return dependent_node({}, begin, end, *result, ValueCategory::lvalue);
  // /5: the type a reference refers to, without its top-level cv-qualifiers. /6 (via /5): a
  // class type, or a reference to one, is completely defined.
  t = Types::unqualified(types().canonical(types().referee(t)));
  if (types().is_class(t) && !require_complete(t, begin)) return fail;
  return typeid_static(t, *result, begin, end);
}

auto Sema::typeid_of_expression(Ex e, u32 begin, u32 end) -> Ex {
  const Ex fail{NodeId::none, begin, end};
  if (!e.ok()) return fail;
  if (!q_->rtti_enabled()) {
    diag(begin, Diag::rtti_disabled, lex::Tk::kw_typeid);
    return fail;
  }
  const auto result = typeid_result(begin);
  if (!result) return fail;
  if (dependent(e)) return dependent_node({e}, begin, end, *result, ValueCategory::lvalue);
  const QualType type = Types::unqualified(types().canonical(types().referee(e.type())));
  if (types().is_class(type)) {
    // /4: a class type is completely defined.
    if (!require_complete(type, begin)) return fail;
    // /3: a glvalue of polymorphic class type designates its most derived object, whose
    // descriptor its virtual table holds. Only this operand is evaluated.
    const ClassRec* record = class_rec(types().class_of(type));
    if (record && record->polymorphic && e.glvalue()) {
      const EntityId bad_typeid = bad_typeid_runtime(*w_);
      if (unevaluated == 0) q_->use_type_info(bad_typeid, Types::unqualified(*result));
      const ExprInfo info{*result, ValueCategory::lvalue, 0};
      return node(ast::TypeidDynamic{info, bad_typeid, at(e, begin)}, begin, end, info);
    }
  }
  // /4: otherwise the expression is an unevaluated operand, and the result designates the
  // descriptor of its static type, without top-level cv-qualifiers (/5).
  return typeid_static(type, *result, begin, end);
}

auto Sema::const_cast_to(Ex e, QualType to, u32 at_) -> Ex {
  if (!e.ok()) return e;
  const Ex fail{NodeId::none, e.begin, e.end};
  const TypeRec destination = types().rec(to);
  const bool reference = destination.kind == TypeKind::reference;
  const QualType target = reference ? destination.inner : Types::unqualified(types().canonical(to));
  const ValueCategory category = !reference ? ValueCategory::prvalue :
      destination.rvalue_ref ? ValueCategory::xvalue : ValueCategory::lvalue;
  if (dependent(e) || types().is_dependent(to))
    return dependent_node({e}, e.begin, e.end, types().is_dependent(to) ? std::nullopt : std::optional(target), category,
                          types().is_dependent(to) ? expr_flag::type_dependent : u8(0));
  const auto invalid = [&] {
    diag(at_, Diag::no_conversion, e.type(), to);
    return fail;
  };
  const auto unsupported = [&] {
    diag(at_, Diag::not_supported, lex::Tk::kw_const_cast);
    return fail;
  };

  // [expr.const.cast]/4: retain the object and change only its glvalue's type/category.
  if (reference) {
    if (!types().is_object(target) || !const_cast_similar(e.type(), target)) return invalid();
    if (e.info.bit_width) {
      diag(at_, Diag::const_cast_bit_field);
      return fail;
    }
    if (!destination.rvalue_ref && e.cat() != ValueCategory::lvalue) return invalid();
    if (!e.glvalue()) {
      // /4: a class prvalue is materialized for `T&&`; the temporary is the result's object.
      if (types().is_array(target)) return unsupported();
      if (!types().is_class(target)) return invalid();
      e = materialize(e, Types::unqualified(types().canonical(e.type())), false);
      if (!e.ok()) return fail;
    }
    // A class or array glvalue names the same object, as a scalar one does (#2396).
    if (types().is_member_pointer(target)) return unsupported();
    return convert_node(e, ast::ConversionKind::qualification, target, category);
  }

  // [expr.const.cast]/1,3: the operand of a pointer cast undergoes the value conversions.
  if (types().is_member_pointer(target) && types().is_member_pointer(e.type())) return unsupported();
  if (!types().is_pointer(target) || types().is_function(types().pointee(target))) return invalid();
  if (types().is_array(e.type()) && !e.glvalue())
    return const_cast_similar(types().rec(e.type()).inner, types().pointee(target)) ? unsupported() : invalid();
  if (!types().is_pointer(e.type()) && !types().is_array(e.type())) return invalid();
  Ex value = rvalue(e);
  if (!value.ok()) return fail;
  if (!const_cast_similar(value.type(), target)) return invalid();
  return convert_node(value, ast::ConversionKind::qualification, target);
}

auto Sema::reinterpret_cast_to(Ex e, QualType to, u32 at_) -> Ex {
  if (!e.ok()) return e;
  const Ex fail{NodeId::none, e.begin, e.end};
  const TypeRec destination = types().rec(to);
  const bool reference = destination.kind == TypeKind::reference;
  const QualType target = reference ? destination.inner : Types::unqualified(to);
  const ValueCategory category = !reference ? ValueCategory::prvalue :
      destination.rvalue_ref ? ValueCategory::xvalue : ValueCategory::lvalue;
  if (dependent(e) || types().is_dependent(to))
    return dependent_node({e}, e.begin, e.end, types().is_dependent(to) ? std::nullopt : std::optional(target), category,
                          types().is_dependent(to) ? expr_flag::type_dependent : u8(0));
  const auto unsupported = [&] {
    diag(at_, Diag::not_supported, lex::Tk::kw_reinterpret_cast);
    return fail;
  };
  const auto invalid = [&](QualType from) {
    diag(at_, Diag::no_conversion, from, to);
    return fail;
  };
  const auto object_pointer = [&](QualType t) {
    if (!types().is_pointer(t)) return false;
    QualType pointee = types().pointee(t);
    return types().is_object(pointee) || types().is_void(pointee);
  };
  const auto function_pointer = [&](QualType t) {
    return types().is_pointer(t) && types().is_function(types().pointee(t));
  };
  const auto pointer_conversion = [&](QualType from, QualType into) {
    return (object_pointer(from) || function_pointer(from)) && (object_pointer(into) || function_pointer(into));
  };
  // GCC folds a cast to the operand's own type, including its cv-qualifiers, into the operand,
  // which constant evaluation then accepts.
  const bool gcc = compatibility() == ast::Compatibility::gcc;

  // /11: a glvalue of type T1 names the same object as a T2 glvalue when a T1 pointer can be
  // reinterpreted as a T2 pointer. The operand keeps its object; no temporary is created.
  if (reference) {
    if (!e.glvalue()) {
      diag(at_, Diag::reinterpret_rvalue_reference, to);
      return fail;
    }
    if (e.info.bit_width) {
      diag(at_, Diag::reinterpret_bit_field);
      return fail;
    }
    if (!types().is_object(target) || !types().is_object(e.type())) return unsupported();
    const QualType from = types().pointer(e.type()), into = types().pointer(target);
    if (casts_away_constness(from, into)) {
      diag(at_, Diag::reinterpret_casts_away_qualifiers, from, into);
      return fail;
    }
    if (gcc && types().canonical(e.type()) == types().canonical(target))
      return convert_node(e, ast::ConversionKind::qualification, target, category);
    return convert_node(e, ast::ConversionKind::reinterpret, target, category);
  }

  Ex v = rvalue(e);
  if (!v.ok()) return v;
  QualType from = Types::unqualified(v.type());
  const bool identity = types().canonical(from) == types().canonical(target);
  // /2: an integral, enumeration or pointer value converts to its own type.
  if (identity && (types().is_integral(target) || types().is_enum(target) || types().is_pointer(target)))
    return gcc ? v : convert_node(v, ast::ConversionKind::reinterpret, target);
  unsigned pointer_bits = w_->target.pointer_size * 8;
  if ((object_pointer(from) || function_pointer(from)) && types().is_integral(target)) {
    unsigned bits = shape(w_->target, *types().builtin_of(target)).bits;
    if (bits >= pointer_bits) return convert_node(v, ast::ConversionKind::pointer_to_integral, target);
    return invalid(from);
  }
  if (types().is_integral(from) && (object_pointer(target) || function_pointer(target)) &&
      shape(w_->target, *types().builtin_of(from)).bits >= pointer_bits)
    return convert_node(v, ast::ConversionKind::integral_to_pointer, target);
  // /6, /7, /8: between object pointers, between function pointers, and (conditionally
  // supported, as on every target ycxx has) between the two.
  if (pointer_conversion(from, target)) {
    if (casts_away_constness(from, target)) {
      diag(at_, Diag::reinterpret_casts_away_qualifiers, from, to);
      return fail;
    }
    return convert_node(v, ast::ConversionKind::reinterpret, target);
  }
  // Valid forms not supported yet: member pointers (/10), std::nullptr_t to an integer (/4),
  // and an enumeration or a narrower integer to a pointer (/5).
  if (types().is_member_pointer(from) || types().is_member_pointer(target) ||
      (types().is(from, Builtin::nullptr_t) && types().is_integral(target)) ||
      ((types().is_integral(from) || types().is_enum(from)) && types().is_pointer(target)))
    return unsupported();
  return invalid(from);
}

auto Sema::c_style_cast_to(Ex e, QualType to, u32 at_) -> Ex {
  if (e.ok() && !dependent(e) && !types().is_dependent(to) &&
      types().is_pointer(e.type()) && types().is_pointer(to)) {
    const auto from = types().pointee(e.type());
    const auto target = types().pointee(to);
    if (types().is_array(from) != types().is_array(target) && types().is_object(from) &&
        types().is_object(target) && !casts_away_constness(e.type(), to)) {
      // [expr.cast] permits reinterpretation when these object pointer shapes differ.
      return reinterpret_cast_to(e, to, at_);
    }
  }
  return static_cast_to(e, to, at_);
}

auto Sema::new_class_initializer(QualType t, const std::optional<std::vector<Ex>>& args, const Braced* braces, u32 begin, u32 end) -> Ex {
  Ex fail{NodeId::none, begin, end};
  if (braces) {
    if (braces->clauses.empty() && compatibility() == ast::Compatibility::gcc && is_union(t) && is_aggregate(t)) {
      const auto& fields = class_rec(types().class_of(t))->fields;
      // GCC checks the implicit default constructor on this allocation path. A variant with
      // a nontrivial default constructor deletes it when no member has an initializer.
      const bool has_default = std::ranges::any_of(fields, [](const FieldRec& field) {
        return field.dmi || field.init != ConstId::none;
      });
      // A contributing class ends the search, so every previously visited class can be skipped.
      std::set<EntityId> visited;
      if (!has_default && std::ranges::any_of(fields, [&](const FieldRec& field) {
            const QualType element = types().innermost_array_element(field.type);
            const ClassRec* variant = types().is_class(element) ? class_rec(types().class_of(element)) : nullptr;
            // Preserve the immediate variant's exemption. The narrower proof applies below it.
            return variant && !variant->trivial_defaulted_default_ctor &&
                   (gcc_union_variant_prevents_implicit_default(field.type, visited) || default_deleted(field.type));
          })) {
        diag(begin, Diag::deleted_constructor, t);
        return fail;
      }
    }
    return list_init(t, *braces);
  }
  if (args && args->empty()) return value_init(t, end, end);
  if (!args) {
    if (default_deleted(t)) {
      diag(begin, Diag::deleted_constructor, t);
      return fail;
    }
    Ex init = default_init(t, end, end);
    if (init.ok() && Types::is_const(types().canonical(t)) && !const_default_constructible(t)) {
      diag(begin, Diag::new_const_uninitialized, t);
      return fail;
    }
    return init;
  }
  if (std::ranges::any_of(*args, [](const Ex& e) { return !e.ok(); })) return fail;
  if (std::ranges::any_of(*args, [&](const Ex& e) { return is_braced(e); })) {
    diag(begin, Diag::not_supported, lex::Tk::l_brace);  // a braced argument in parentheses (#293)
    return fail;
  }
  const u32 open = args->front().begin;
  const bool aggregate = can_parenthesize_aggregate(t, *args, !immediate_context);
  if (aggregate || has_user_ctors(t) || args->size() != 1)
    return construct(t, *args, open, end, aggregate ? Construction::direct_paren_aggregate : Construction::direct);
  return convert(args->front(), t, open);
}

auto Sema::placement_allocation_call(std::string_view name, Ex size, std::span<const Ex> placement, u32 begin) -> Ex {
  Ex fail{NodeId::none, begin, begin};
  std::vector<Ex> arguments{size};
  arguments.insert(arguments.end(), placement.begin(), placement.end());
  const u32 end = placement.back().end;
  Ex allocation = call(allocation_name_expr(name, begin, begin), std::move(arguments), end, end,
                       std::nullopt, /*enum_operator=*/false, /*implicit_allocation_size=*/true);
  if (!allocation.ok() || dependent(allocation)) return allocation;
  const auto selected = as<ast::Call>(allocation);
  if (!selected || selected->function == EntityId::none ||
      w_->entities.rec(selected->function).scope != EntityId::none) {
    diag(begin, Diag::not_supported, lex::Tk::kw_new);
    return fail;
  }
  return allocation;
}

namespace {

struct UsualDeallocationType {
  bool destroying = false;
  bool sized = false;
  bool aligned = false;
};

// Usual deallocation permits these optional parameters in order after the pointer
// ([basic.stc.dynamic.deallocation]/3). Placement matching also uses this classification.
std::optional<UsualDeallocationType> usual_deallocation_type(Sema& sema, QualType type) {
  auto& types = sema.types();
  const auto function = types.rec(types.canonical(type));
  const auto params = function.params;
  if (function.kind != TypeKind::function || function.variadic || params.empty()) return std::nullopt;
  const auto size_type = types.canonical(sema.builtin(sema.world().target.size_type));
  const auto void_pointer = types.canonical(types.pointer(sema.builtin(Builtin::void_)));
  const auto aligned_allocation = sema.world().allocation_function(AllocationFunction::allocate_aligned).type;
  const auto alignment = types.canonical(types.rec(aligned_allocation).params[1]);
  const auto destroying_tag = [&](QualType p) {
    p = types.canonical(p);
    if (!types.is_class(p)) return false;
    const auto& entities = sema.world().entities;
    const auto& names = sema.ins().names;
    const EntityRec& tag = entities.rec(types.class_of(p));
    if (names.spelling(tag.name) != "destroying_delete_t" || tag.scope == EntityId::none) return false;
    const EntityRec& ns = entities.rec(tag.scope);
    return ns.kind == EntityKind::namespace_ && ns.scope == EntityId::none && names.spelling(ns.name) == "std";
  };
  UsualDeallocationType result;
  std::size_t i = 1;
  if (i < params.size() && destroying_tag(params[i])) result.destroying = true, ++i;
  if (i < params.size() && types.canonical(params[i]) == size_type) result.sized = true, ++i;
  if (i < params.size() && types.canonical(params[i]) == alignment) result.aligned = true, ++i;
  if (i != params.size() || (!result.destroying && types.canonical(params[0]) != void_pointer)) return std::nullopt;
  return result;
}

bool placement_parameters_match(Types& types, const TypeRec& allocation, const TypeRec& deallocation) {
  if (deallocation.kind != TypeKind::function || deallocation.variadic != allocation.variadic ||
      deallocation.params.size() != allocation.params.size()) return false;
  for (std::size_t i = 1; i < deallocation.params.size(); ++i)
    if (types.canonical(deallocation.params[i]) != types.canonical(allocation.params[i])) return false;
  return true;
}

}  // namespace

auto Sema::matching_placement_deallocation(EntityId allocation, bool array, u32 at) -> EntityId {
  const TypeRec allocating = types().rec(types().canonical(w_->entities.rec(allocation).type));
  const auto name = allocation_name(AllocationFunction::deallocate, array);
  auto decls = written_allocation_declarations(ins().names.intern(name));
  std::erase_if(decls, [](const ast::DeclSema& d) { return d.kind != ast::DeclKind::function; });
  if (decls.empty()) return EntityId::none;

  // [expr.new]/30: replace the templates by their specializations deduced from the
  // deallocation arguments. Deduction sees the converted placement argument types.
  const QualType result = builtin(Builtin::void_);
  auto params = allocating.params;
  params.front() = types().pointer(result);
  const auto matches_parameters = [&](QualType type) {
    return placement_parameters_match(types(), allocating, types().rec(types().canonical(type)));
  };
  std::vector<AddressMatch> matches;
  if (compatibility() == ast::Compatibility::spec) {
    std::vector<ArgShape> arguments;
    arguments.reserve(params.size());
    for (const QualType param : params) {
      const auto p = types().rec(param);
      arguments.push_back({types().referee(param), p.kind == TypeKind::reference && !p.rvalue_ref});
    }
    Templates t = templates_for_use(at);
    for (const ast::DeclSema& d : decls) {
      if (!(d.flags & decl_flag::template_)) {
        if (matches_parameters(d.type) && constraints_satisfied(d)) matches.push_back({d.entity, d.type, &d});
      } else if (auto args = t.deduce_call(d, arguments, {})) {
        // The identical-parameter check precedes associated constraint satisfaction.
        const auto type = t.specialization_type(d, *args);
        if (type && matches_parameters(*type) && constraints_satisfied(d, *args))
          matches.push_back({specialization(d, *args, *type), *type, &d});
      }
    }
  } else {
    // GCC and Clang deduce against the exact deallocation function type. GCC then orders
    // the matching functions, while Clang requires a unique match.
    const auto target = types().function(result, params, allocating.variadic, ast::LangLinkage::cxx,
                                         Cv::none, ast::RefQual::none, /*noexcept=*/true);
    const Ex site{NodeId::none, at, at};
    matches = address_matches(AddressSet{site, false, &decls}, target, compatibility() == ast::Compatibility::gcc);
  }
  EntityId found = EntityId::none;
  for (const AddressMatch& match : matches) {
    if (!matches_parameters(match.type) || match.entity == found) continue;
    if (found != EntityId::none) return EntityId::none;  // not unambiguous
    found = match.entity;
  }
  if (found != EntityId::none && !unevaluated && w_->entities.rec(found).templ != EntityId::none)
    demands.push_back({found, ast::Loc{item_, loc_base_ + at}});
  return found;
}

auto Sema::class_deallocation(EntityId c, QualType t, u32 at, bool required) -> std::optional<std::optional<Deallocation>> {
  const NameId name = ins().names.intern(allocation_name(AllocationFunction::deallocate));
  const auto found = find_member(c, name);
  if (!found) return std::nullopt;
  if (found->ambiguous) {
    diag(at, Diag::ambiguous_member, name, types().class_type(c));
    return std::optional<Deallocation>{};
  }
  struct Usual {
    const MemberDeclRec* member;
    UsualDeallocationType type;
  };
  std::vector<Usual> usual;
  for (const MemberDeclRec* m : member_functions(found->owner, name)) {
    if (m->is_template) continue;
    if (const auto signature = usual_deallocation_type(*this, m->type)) usual.push_back({m, *signature});
  }
  // [expr.delete]/10: destroying functions first; then those without an alignment parameter, as
  // this slice allocates no type with new-extended alignment; then, in a class, the one without
  // a size parameter.
  if (std::ranges::any_of(usual, [](const Usual& u) { return u.type.destroying; }))
    std::erase_if(usual, [](const Usual& u) { return !u.type.destroying; });
  if (std::ranges::any_of(usual, [](const Usual& u) { return !u.type.aligned; }))
    std::erase_if(usual, [](const Usual& u) { return u.type.aligned; });
  if (usual.size() > 1) std::erase_if(usual, [](const Usual& u) { return u.type.sized; });
  if (usual.size() != 1) {
    if (!required) return std::optional<Deallocation>{Deallocation{}};
    diag(at, Diag::class_deallocation_missing, t, name);
    return std::optional<Deallocation>{};
  }
  const auto& [selected, signature] = usual.front();
  if (selected->is_deleted) {
    // GCC permits a deleted usual function as failed-initialization cleanup and emits no call.
    if (!required && compatibility() == ast::Compatibility::gcc) return std::optional<Deallocation>{Deallocation{}};
    diag(at, Diag::deleted_function, name);
    return std::optional<Deallocation>{};
  }
  // A destroying operator delete runs instead of the destructor (#293); an aligned one releases
  // storage this slice never allocates.
  if (signature.destroying || signature.aligned) {
    diag(at, Diag::not_supported, lex::Tk::kw_delete);
    return std::optional<Deallocation>{};
  }
  if (!check_access(found->owner, selected->entity, name, at, c)) return std::optional<Deallocation>{};
  return std::optional<Deallocation>{Deallocation{selected->entity, signature.sized}};
}

auto Sema::matching_member_deallocation(EntityId c, EntityId allocation) -> EntityId {
  // As `matching_placement_deallocation`, among the functions class lookup finds ([expr.new]/28).
  const NameId name = ins().names.intern(allocation_name(AllocationFunction::deallocate));
  const auto found = find_member(c, name);
  if (!found || found->ambiguous) return EntityId::none;
  const TypeRec allocating = types().rec(types().canonical(w_->entities.rec(allocation).type));
  EntityId match = EntityId::none;
  for (const MemberDeclRec* m : member_functions(found->owner, name)) {
    if (m->is_template) continue;
    const TypeRec releasing = types().rec(types().canonical(m->type));
    if (!placement_parameters_match(types(), allocating, releasing) || m->entity == match) continue;
    if (match != EntityId::none) return EntityId::none;
    match = m->entity;
  }
  return match;
}

auto Sema::new_object(QualType t, const std::optional<std::vector<Ex>>& args, const Braced* braces, u32 begin, u32 end, std::span<const Ex> placement, bool global) -> Ex {
  Ex fail{NodeId::none, begin, end};
  const bool placed = !placement.empty();
  if (types().has_placeholder(t)) {
    diag(begin, Diag::not_supported, lex::Tk::kw_new);
    return fail;
  }
  if (types().is_dependent(t)) {
    // The instantiation analyses the new-expression's tokens again with T bound ([temp.res]).
    std::vector<Ex> ops(placement.begin(), placement.end());
    if (args) ops.insert(ops.end(), args->begin(), args->end());
    if (braces)
      for (const Braced::Clause& c : braces->clauses)
        if (!c.list) ops.push_back(c.expr);
    if (std::ranges::any_of(ops, [](const Ex& e) { return !e.ok(); })) return fail;
    return dependent_node(ops, begin, end);
  }
  if (!types().is_object(t)) {
    diag(begin, Diag::new_requires_object, t);
    return fail;
  }
  if (types().is_class(t) && !require_complete(t, begin)) return fail;
  if (!require_concrete_object(t, begin)) return fail;
  const bool class_type = types().is_class(t);
  if (class_type && !require_valid_object_layout(t, begin)) return fail;
  if (class_type && !layout_of(t, true)) {
    diag(begin, Diag::not_supported, lex::Tk::kw_new);
    return fail;
  }
  const auto extended = new_extended_alignment(t);
  if (!class_type && !scalar_allocation_type(t)) {
    diag(begin, Diag::not_supported, lex::Tk::kw_new);
    return fail;
  }
  if (placed) {
    auto alignment = layout_of(t, true);
    // [expr.new]: this slice supplies no alignment argument for a new-extended alignment.
    if (!alignment || *alignment > w_->target.default_new_alignment) {
      diag(begin, Diag::not_supported, lex::Tk::kw_new);
      return fail;
    }
  }

  Ex init;
  if (class_type) {
    init = new_class_initializer(t, args, braces, begin, end);
  } else if (braces) {
    init = list_init(t, *braces);
  } else if (!args) {
    if (Types::is_const(types().canonical(t))) {
      diag(begin, Diag::new_const_uninitialized, t);
      return fail;
    }
    init = default_init(t, end, end);
  } else if (args->empty()) {
    init = value_init(t, end, end);
  } else {
    if (args->size() != 1) {
      diag((*args)[1].begin, Diag::too_many_initializers, t);
      return fail;
    }
    const Ex& value = args->front();
    if (!value.ok()) return fail;
    if (is_braced(value)) {
      diag(value.begin, Diag::braces_for_scalar, t);
      return fail;
    }
    // [dcl.init.general]: direct-initialization of bool from std::nullptr_t yields false.
    init = types().is(t, Builtin::bool_) && types().is(value.type(), Builtin::nullptr_t)
        ? to_bool(value, value.begin) : convert(value, t, value.begin);
  }
  // [expr.new]/12, /28: without a leading `::`, a class's own allocation and deallocation
  // functions, found in its scope or a base's, come before the global ones ([class.free]).
  const EntityId cls = class_type ? types().class_of(t) : EntityId::none;
  const NameId new_name = ins().names.intern(allocation_name(AllocationFunction::allocate));
  const NameId delete_name = ins().names.intern(allocation_name(AllocationFunction::deallocate));
  const bool member_allocation = class_type && !global && find_member(cls, new_name).has_value();
  const bool member_release = class_type && !global && find_member(cls, delete_name).has_value();
  // A class's own functions for a new-extended alignment try the aligned forms first
  // ([expr.new]/19, [expr.delete]/10), which this slice does not select (#2149).
  if (extended && (member_allocation || member_release)) {
    diag(begin, Diag::not_supported, lex::Tk::kw_new);
    return fail;
  }
  if (!init.ok() || (!placed && !member_allocation && !extended && ambiguous_allocation(begin, false))) return fail;
  QualType pointer = types().pointer(t);
  if (!placed && !member_allocation && dependent(init)) return dependent_node({init}, begin, end, pointer);

  Ex size = size_of(t, false, begin, begin);
  if (!size.ok()) return fail;
  Ex allocation;
  bool reuses_storage = false;
  EntityId deallocation = EntityId::none;
  bool deallocation_sized = true;
  if (member_allocation) {
    const auto callee = class_member(cls, new_name, begin, begin, begin);
    if (!callee || !callee->ok()) return fail;
    std::vector<Ex> arguments{size};
    arguments.insert(arguments.end(), placement.begin(), placement.end());
    allocation = call(*callee, std::move(arguments), end, end,
                      std::nullopt, /*enum_operator=*/false, /*implicit_allocation_size=*/true);
    if (!allocation.ok()) return fail;
    if (dependent(allocation) || dependent(init)) return dependent_node({allocation, init}, begin, end, pointer);
    const auto selected = as<ast::Call>(allocation);
    if (!selected || selected->function == EntityId::none) {
      diag(begin, Diag::not_supported, lex::Tk::kw_new);
      return fail;
    }
  } else if (placed) {
    const auto name = allocation_name(AllocationFunction::allocate);
    allocation = placement_allocation_call(name, size, placement, begin);
    if (!allocation.ok()) return fail;
    if (dependent(allocation)) return dependent_node({allocation, init}, begin, end, pointer);
    const EntityId selected = as<ast::Call>(allocation)->function;
    reuses_storage = w_->matches_reserved_placement_function(name, w_->entities.rec(selected).type);
    if (dependent(init)) return dependent_node({allocation, init}, begin, end, pointer);
  } else {
    allocation = usual_allocation_call(size, begin, false, extended);
    if (!allocation.ok()) return fail;
  }
  // [expr.new]/28: the deallocation function an exception from the initialization calls. A
  // placement allocation function's matches its parameters after the first; a usual one's is
  // the one a delete-expression would select ([expr.delete]), which takes the size as the global
  // one does ([basic.stc.dynamic.deallocation]).
  const EntityId allocator = as<ast::Call>(allocation)->function;
  if (reuses_storage) {
  } else if (placed) {
    deallocation = member_release ? matching_member_deallocation(cls, allocator)
                                  : matching_placement_deallocation(allocator, false, begin);
    if (deallocation != EntityId::none) {
      const auto& function = w_->entities.rec(deallocation);
      // [basic.stc.dynamic.deallocation]/3: a template specialization is never usual.
      if (function.templ == EntityId::none && usual_deallocation_type(*this, function.type)) {
        diag(begin, Diag::placement_matches_usual_delete, function.name);
        return fail;
      }
      if (member_release) {
        if (const MemberDeclRec* member = member_decl(deallocation); member && member->is_deleted) {
          diag(begin, Diag::deleted_function, function.name);
          return fail;
        }
        if (!check_access(function.scope, deallocation, function.name, begin, cls)) return fail;
      }
    }
  } else if (member_release) {
    const auto release = class_deallocation(cls, t, begin, /*required=*/false);
    if (!*release) return fail;
    deallocation = (*release)->function;
    deallocation_sized = (*release)->sized;
  } else {
    // The global function a delete-expression selects ([expr.delete]/10), sized or not being
    // unspecified: sized, as GCC 16.2 and Clang 23 do; for a new-extended alignment the unsized
    // aligned one, as both do on this path (`new-extended-release.run.cpp`).
    deallocation = w_->allocation_function(extended ? AllocationFunction::deallocate_aligned
                                                    : AllocationFunction::deallocate_sized).entity;
    q_->use_allocation_function(deallocation, extended.has_value());
  }
  ExprInfo info{pointer, ValueCategory::prvalue, 0};
  const ast::UsualRelease release = !placed && extended ? ast::UsualRelease::aligned
                                    : deallocation_sized  ? ast::UsualRelease::sized
                                                          : ast::UsualRelease::storage;
  return node(ast::NewObject{info, at(allocation, begin), at(init, begin), placed, reuses_storage, release,
                             deallocation},
              begin, end, info);
}

auto Sema::delete_object(Ex e, u32 begin, u32 end, bool global) -> Ex {
  Ex fail{NodeId::none, begin, end};
  if (!e.ok()) return fail;
  QualType v = builtin(Builtin::void_);
  if (dependent(e)) return dependent_node({e}, begin, end, v);
  if (types().is_class(e.type()) || types().is_array(e.type())) {
    diag(begin, Diag::not_supported, lex::Tk::kw_delete);  // only pointer operands in this slice
    return fail;
  }
  if (!types().is_pointer(e.type()) || !types().is_object(types().pointee(e.type()))) {
    diag(begin, Diag::delete_requires_pointer, e.type());
    return fail;
  }
  QualType t = types().pointee(e.type());
  // [expr.delete]/5: deleting an object of incomplete class type is ill-formed.
  if (types().is_class(t) && !require_complete(t, begin)) return fail;
  EntityId destructor = EntityId::none;
  std::optional<u32> deleting_slot;
  if (types().is_class(t)) {
    const ClassRec* r = class_rec(types().class_of(t));
    if (!require_valid_object_layout(t, begin)) return fail;
    // A new-extended alignment selects the global aligned function. A class's own functions
    // and a deleting destructor's release do not take it in this slice (#2149).
    if (!r || !layout_of(t, true) ||
        (new_extended_alignment(t) &&
         (r->virtual_destructor || (!global && find_member(types().class_of(t), ins().names.intern(
                                                   allocation_name(AllocationFunction::deallocate))))))) {
      diag(begin, Diag::not_supported, lex::Tk::kw_delete);
      return fail;
    }
    if (!check_destructor_access(t, begin)) return fail;
    destructor = destructor_of(t);
    if (r->virtual_destructor) {
      // The native deleting entry owns destruction and deallocation of the dynamic object.
      if (!global && r->dynamic && r->destructor_noexcept.value_or(false))
        deleting_slot = r->dynamic->slot_of(destructor, VirtualSlotKind::deleting_destructor);
      if (!deleting_slot) {
        diag(begin, Diag::not_supported, lex::Tk::kw_delete);
        return fail;
      }
    }
  } else if (!scalar_allocation_type(t)) {
    diag(begin, Diag::not_supported, lex::Tk::kw_delete);
    return fail;
  }
  Ex pointer = rvalue(e);
  if (!pointer.ok()) return fail;
  ExprInfo info{v, ValueCategory::prvalue, 0};
  // [expr.delete]/9: without a leading `::`, the usual deallocation function the class declares,
  // or a base, before the global one ([class.free]). With a virtual destructor the deleting entry
  // releases the storage, but access and deletion are still checked in the static type ([expr.delete]).
  Deallocation release;
  if (types().is_class(t) && !global) {
    const auto found = class_deallocation(types().class_of(t), t, begin);
    if (found && !*found) return fail;
    if (found) release = **found;
  }
  if (deleting_slot) return node(ast::VirtualDelete{info, at(pointer, begin), *deleting_slot}, begin, end, info);
  // [expr.delete]/10, /11: the global sized function, aligned for a new-extended alignment,
  // which then also receives the alignment.
  const auto extended = new_extended_alignment(t);
  if (release.function == EntityId::none) {
    release = {w_->allocation_function(extended ? AllocationFunction::deallocate_sized_aligned
                                                : AllocationFunction::deallocate_sized).entity, true};
    q_->use_allocation_function(release.function, extended.has_value());
  }
  std::vector<Child> arguments;
  if (release.sized) {
    const Ex size = size_of(t, false, begin, begin);
    if (!size.ok()) return fail;
    arguments.push_back(at(size, begin));
  }
  if (extended) {
    const Ex alignment = alignment_argument(*extended, begin);
    if (!alignment.ok()) return fail;
    arguments.push_back(at(alignment, begin));
  }
  return node(ast::DeleteObject{info, release.function, at(pointer, begin), b_->list(std::span<const Child>(arguments)),
                                destructor},
              begin, end, info);
}

auto Sema::arithmetic_array_bound(Ex bound, bool clang_wide) -> bool {
  auto integral = [&](const ExprInfo& info) {
    const auto type = types().builtin_of(info.type);
    if (info.category != ValueCategory::prvalue || !type || !ast::is_integral(*type)) return false;
    const auto width = ast::width_of(w_->target, *type);
    return width != 0 && width <= (clang_wide ? 128 : 64);
  };
  std::vector<NodeId> pending{bound.id};
  while (!pending.empty()) {
    const Ex e{pending.back()};
    pending.pop_back();
    if (auto lit = as<ast::Literal>(e)) {
      if (!integral(lit->info) || !ins().values.is<ast::VInt>(lit->value)) return false;
    } else if (auto paren = as<ast::Paren>(e)) {
      if (!integral(paren->info)) return false;
      pending.push_back(paren->operand.id);
    } else if (auto unary = as<ast::Unary>(e)) {
      if (!integral(unary->info) || (unary->op != ast::UnaryOp::plus && unary->op != ast::UnaryOp::minus)) return false;
      pending.push_back(unary->operand.id);
    } else if (auto binary = as<ast::Binary>(e)) {
      using enum ast::BinaryOp;
      if (!integral(binary->info) || (binary->op != add && binary->op != sub && binary->op != mul)) return false;
      pending.push_back(binary->rhs.id);
      pending.push_back(binary->lhs.id);
    } else if (auto shift = as<ast::OrderedBinary>(e)) {
      if (!clang_wide || !integral(shift->info) ||
          (shift->op != ast::OrderedOp::shl && shift->op != ast::OrderedOp::shr)) return false;
      pending.push_back(shift->rhs.id);
      pending.push_back(shift->lhs.id);
    } else if (auto conversion = as<ast::ImplicitConversion>(e)) {
      if (!integral(conversion->info) || conversion->conversion != ast::ConversionKind::integral ||
          conversion->function != EntityId::none) return false;
      pending.push_back(conversion->operand.id);
    } else {
      return false;
    }
  }
  return true;
}

auto Sema::new_array(QualType t, Ex bound, bool literal_arithmetic_bound, const std::optional<std::vector<Ex>>& args, const Braced* braces, u32 begin, u32 end, std::span<const Ex> placement) -> Ex {
  Ex fail{NodeId::none, begin, end};
  if (!bound.ok()) return fail;
  const bool placed = !placement.empty();
  if (!types().is_object(t)) {
    diag(begin, Diag::new_requires_object, t);
    return fail;
  }
  if (types().has_placeholder(t) || (args && !args->empty()) || (braces && !braces->clauses.empty())) {
    diag(begin, Diag::not_supported, lex::Tk::kw_new);
    return fail;
  }
  if (types().is_dependent(t)) {
    // The specialization checks the allocated element type and its initialization on replay.
    Ex count = convert(bound, builtin(w_->target.size_type), bound.begin);
    if (!count.ok()) return fail;
    std::vector<Ex> ops{count};
    ops.insert(ops.end(), placement.begin(), placement.end());
    return dependent_node(ops, begin, end, types().pointer(t));
  }
  if (!require_concrete_object(t, begin)) return fail;
  if (!scalar_allocation_type(t)) {
    diag(begin, Diag::not_supported, lex::Tk::kw_new);
    return fail;
  }
  if (!args && !braces && Types::is_const(types().canonical(t))) {
    diag(begin, Diag::new_const_uninitialized, t);
    return fail;
  }
  const QualType size_type = builtin(w_->target.size_type);
  Ex count = convert(bound, size_type, bound.begin);
  if (!count.ok() || (!placed && ambiguous_allocation(begin, true))) return fail;
  QualType pointer = types().pointer(t);
  if (dependent(count)) {
    std::vector<Ex> ops{count};
    ops.insert(ops.end(), placement.begin(), placement.end());
    return dependent_node(ops, begin, end, pointer);
  }
  bool layout_overflow = false;
  auto size = layout_of(t, false, &layout_overflow);
  if (!size) {
    if (layout_overflow) diag(begin, types().is_array(t) ? Diag::array_too_large : Diag::record_too_large);
    else diag(begin, Diag::not_supported, lex::Tk::kw_new);
    return fail;
  }
  const auto known = !unevaluated && constant_of ? constant_of(bound) : std::nullopt;
  const auto bound_builtin = types().builtin_of(bound.type());
  const bool clang_wide = compatibility() == ast::Compatibility::clang && known && bound_builtin &&
      ast::is_integral(*bound_builtin) && ast::width_of(w_->target, *bound_builtin) >
      ast::width_of(w_->target, w_->target.size_type);
  auto checked = known;
  if (clang_wide) checked = ast::convert_integral(ins(), w_->target, *known, size_type);
  if (checked && !valid_new_bound(bound, *size, *checked)) return fail;
  if (clang_wide && ast::int_bits(ins(), *known) != ast::int_bits(ins(), *checked))
    diag(bound.begin, Diag::new_bound_conversion, *known, *checked);

  Ex init = braces ? list_init(t, *braces) : args ? value_init(t, end, end) : default_init(t, end, end);
  if (!init.ok()) return fail;
  // The allocation call's first argument is the element size; the lowering multiplies it by the
  // bound ([expr.new]/9). Overload resolution sees an argument of type size_t either way.
  const Ex element_size = literal(size_type, w_->values.integer(size_type, *size), ValueCategory::prvalue, begin, begin);
  Ex allocation{NodeId::none, begin, begin};
  if (placed) {
    allocation = placement_allocation_call(allocation_name(AllocationFunction::allocate, true), element_size,
                                           placement, begin);
    if (!allocation.ok()) return fail;
    if (dependent(allocation)) return dependent_node({count, allocation}, begin, end, pointer);
  }
  // A bound of literal arithmetic becomes its value; any other bound no wider than size_t is
  // evaluated, since its conversion keeps every bit. Other bounds are not lowered yet, and an
  // unevaluated operand keeps its allocation call for [expr.unary.noexcept].
  bool lowered = false;
  if (!unevaluated && !braces) {
    if (literal_arithmetic_bound && checked && arithmetic_array_bound(bound, clang_wide) &&
        ins().values.is<ast::VInt>(*checked) && ins().values.get<ast::VInt>(*checked).bits.hi == 0) {
      count = literal(size_type, w_->values.integer(size_type, ins().values.get<ast::VInt>(*checked).bits.lo),
                      ValueCategory::prvalue, bound.begin, bound.end);
      lowered = true;
    } else if (!clang_wide && bound_builtin && ast::is_integral(*bound_builtin) &&
               ast::width_of(w_->target, *bound_builtin) <= ast::width_of(w_->target, w_->target.size_type)) {
      lowered = true;
    }
  }
  if (!placed && lowered) allocation = usual_allocation_call(element_size, begin, /*array=*/true);
  if (!lowered && !unevaluated) allocation = {NodeId::none, begin, begin};
  ExprInfo info{pointer, ValueCategory::prvalue, 0};
  return node(ast::NewArray{info, at(count, begin), at(allocation, begin), at(init, begin)}, begin, end, info);
}

auto Sema::size_of(QualType t, bool align, u32 begin, u32 end) -> Ex {
  QualType st = builtin(w_->target.size_type);
  if (types().is_dependent(t)) return dependent_node({}, begin, end, st);
  t = types().referee(t);  // [expr.sizeof]/2, [expr.alignof]/3
  const QualType element = types().innermost_array_element(t);
  if (const EnumRec* e = types().is_enum(element) ? q_->defining_enum(types().enum_of(element)) : nullptr;
      e && !e->fixed) {
    diag(begin, Diag::sizeof_incomplete, t);  // [dcl.enum]/6: incomplete until the closing brace
    return {NodeId::none, begin, end};
  }
  if (deferred_enum_layout(element)) return dependent_node({}, begin, end, st);
  if (compatibility() == ast::Compatibility::clang && types().is_class(element)) {
    const ClassRec* record = class_rec(types().class_of(element));
    if (record && record->clang_weak_alignment) {
      u64 reported = record->clang_weak_alignment;
      if (!align) {
        for (TypeRec array = types().rec(t); array.kind == TypeKind::array; array = types().rec(array.inner)) {
          if (array.bound_value == ConstId::none) {
            diag(begin, Diag::sizeof_incomplete, t);
            return {NodeId::none, begin, end};
          }
          if (!ast::array_size_fits(reported, array.bound, max_array_bytes())) {
            diag(begin, Diag::array_too_large);
            return {NodeId::none, begin, end};
          }
          reported *= array.bound;
        }
      }
      return literal(st, w_->values.integer(st, reported), ValueCategory::prvalue, begin, end);
    }
  }
  if (!has_peer_virtual_layout(t) && !require_supported_virtual_layout(t, begin)) return {NodeId::none, begin, end};
  bool overflow = false;
  std::optional<u64> n = layout_of(t, align, &overflow);
  if (!n) {
    if (overflow) {
      diag(begin, types().is_array(t) && !align ? Diag::array_too_large : Diag::record_too_large);
      return {NodeId::none, begin, end};
    }
    if (type_trait_failed(t)) return {NodeId::none, begin, end};
    if (types().is_function(t) || !is_complete(t)) diag(begin, Diag::sizeof_incomplete, t);
    else diag(begin, Diag::not_supported, align ? lex::Tk::kw_alignof : lex::Tk::kw_sizeof);
    return {NodeId::none, begin, end};
  }
  if (checking_class_alignment && types().is_class(element) && q_->class_layout_uncertain(types().class_of(element))) {
    diag(begin, Diag::class_alignment_uncertain_layout);
    return {NodeId::none, begin, end};
  }
  return literal(st, w_->values.integer(st, *n), ValueCategory::prvalue, begin, end);
}

auto Sema::bit_cast_operand(QualType type, u32 at_, bool destination) -> bool {
  const QualType element = types().innermost_array_element(type);
  if (!types().is_object(type) || types().is(type, Builtin::overload_set) ||
      types().is(type, Builtin::bound_member)) {
    diag(at_, Diag::bit_cast_object, type);
    return false;
  }
  if (destination && types().is_array(type)) {
    diag(at_, Diag::bit_cast_array_result, type);
    return false;
  }
  const EnumRec* definition = types().is_enum(element) ? q_->defining_enum(types().enum_of(element)) : nullptr;
  if (!is_complete(type) || (definition && !definition->fixed)) {
    if (!type_trait_failed(type)) diag(at_, Diag::bit_cast_incomplete, type);
    return false;
  }
  if (types().is_class(element)) {
    const auto* record = class_rec(types().class_of(element));
    // Virtual functions and a nontrivial destructor disprove copyability even
    // for a record whose other special-member facts are incomplete ([class.prop]).
    if (record && (record->polymorphic || record->destructor != EntityId::none ||
                   record->trivially_copyable(compatibility()) == false)) {
      diag(at_, Diag::bit_cast_nontrivial, element);
      return false;
    }
    if (destination && record && record->is_abstract()) {
      diag(at_, Diag::abstract_object, type);
      return false;
    }
  }
  if (!require_valid_object_layout(type, at_)) return false;
  return true;
}

auto Sema::bit_cast_representation(QualType type, u64 size, bool source) -> bool {
  // A standard integer's bits; a signed one has its unsigned counterpart's ([basic.fundamental]).
  const auto unsigned_size = [&](QualType t) -> u64 {
    const auto builtin = types().builtin_of(t);
    if (Types::is_volatile(types().canonical(t)) || !builtin ||
        !(ast::is_standard_unsigned(*builtin) || ast::is_standard_signed(*builtin)))
      return 0;
    const auto bytes = w_->target[*builtin].size;
    return bytes == 1 || bytes == 2 || bytes == 4 || bytes == 8 ? bytes : 0;
  };
  // A binary32 or binary64 object is the bits of the unsigned integer of its width. An x87
  // object is the 128 bits of its storage: the 80-bit encoding, then padding ([bit.cast]/2).
  const auto float_size = [&](QualType t) -> u64 {
    const auto builtin = types().builtin_of(t);
    if (!builtin || !ast::is_floating(*builtin) || !ast::native_values(ast::float_format(ins(), w_->target, t)))
      return 0;
    return w_->target[*builtin].size;
  };
  if (!w_->target.little_endian_unsigned_integers || Types::is_volatile(types().canonical(type))) return false;
  // A `bool` source is its byte, and an object pointer source its address's bits; casting a
  // pointer is never a constant expression ([bit.cast]/3).
  const auto source_size = [&](QualType t) -> u64 {
    if (!source) return 0;
    const QualType c = types().canonical(t);
    if (types().builtin_of(c) == Builtin::bool_) return w_->target[Builtin::bool_].size;
    if (types().is_pointer(c) && types().is_object(types().rec(c).inner)) return w_->target.pointer_size;
    if (w_->target.is_wasm() && types().is_member_pointer(c))
      return types().is_function(types().rec(c).inner) ? 2 * w_->target.pointer_size : w_->target.pointer_size;
    return 0;
  };
  if (!types().is_class(type))
    return size != 0 && (unsigned_size(type) == size || float_size(type) == size || source_size(type) == size);
  const EntityId cls = types().class_of(type);
  const ClassRec* record = class_rec(cls);
  if (!record || record->union_ || record->polymorphic || !record->bases.empty() ||
      record->trivially_copyable(compatibility()) != true) return false;
  const auto layout = class_layout(cls);
  if (!layout || layout->offsets.size() != record->fields.size()) return false;
  u64 offset = 0;
  // An array of them is its elements in order, without padding between them ([dcl.array]).
  const auto unsigned_array_size = [&](this const auto& self, QualType t) -> u64 {
    if (!types().is_array(t)) return unsigned_size(t);
    const TypeRec array = types().rec(t);
    const u64 element = self(array.inner);
    return array.bound != 0 && element ? element * array.bound : 0;
  };
  for (std::size_t i = 0; i < record->fields.size(); ++i) {
    const FieldRec& field = record->fields[i];
    const u64 bytes = unsigned_array_size(field.type);
    if (!bytes || field.bit_width || field.no_unique_address || layout->offsets[i] != offset) return false;
    offset += bytes;
  }
  return offset == size;
}

// [basic.fundamental]: corresponding signed and unsigned integers have the same object
// and value representations. The target proves unsigned int has no padding, so a
// same-width conversion preserves the complete representation ([bit.cast], [conv.integral]).
auto Sema::bit_cast_int_pair(QualType to, QualType from, u64 size) -> bool {
  if (!w_->target.little_endian_unsigned_integers || size != 4 ||
      w_->target[Builtin::unsigned_int].size != size) return false;
  const auto int_scalar = [&](QualType type) {
    const auto builtin = types().builtin_of(type);
    return !Types::is_volatile(types().canonical(type)) &&
           (builtin == Builtin::int_ || builtin == Builtin::unsigned_int);
  };
  return int_scalar(to) && int_scalar(from);
}

auto Sema::bit_cast(QualType destination, Ex source, u32 begin, u32 end, u32 type_at) -> Ex {
  const Ex fail{NodeId::none, begin, end};
  if (!source.ok()) return fail;
  const QualType from = types().referee(source.type());
  const bool destination_dependent = types().is_dependent(destination);
  const bool source_type_dependent = has_proven_dependent_type(source) || types().is_dependent(from);
  if (!destination_dependent && !bit_cast_operand(destination, type_at, true)) return fail;
  if (!source_type_dependent && !bit_cast_operand(from, source.begin, false)) return fail;
  bool supported = false;
  if (!destination_dependent && !source_type_dependent) {
    const auto to_size = bit_cast_size(destination);
    const auto from_size = bit_cast_size(from);
    if (to_size && from_size) {
      if (*to_size != *from_size) {
        diag(begin, Diag::bit_cast_size, destination, from, *to_size, *from_size);
        return fail;
      }
      supported = !source.info.bit_width &&
                  (bit_cast_int_pair(destination, from, *to_size) ||
                   (bit_cast_representation(destination, *to_size) && bit_cast_representation(from, *from_size, true)));
    }
  }
  const bool deferred = destination_dependent || dependent(source);
  if (supported && !deferred && !source.glvalue() && types().is_class(from)) {
    source = materialize(source, from, false);
    if (!source.ok()) return fail;
  }
  const QualType type = types().is_class(destination) || destination_dependent
      ? destination : Types::unqualified(types().canonical(destination));
  u8 flags = 0;
  if (deferred) flags = expr_flag::dependent | (source.info.flags & expr_flag::deferred_decay_copy);
  if (destination_dependent) flags |= expr_flag::type_dependent;
  const ExprInfo info{type, ValueCategory::prvalue, flags};
  return node(ast::BitCast{info, destination, at(source, begin), type_at - begin, supported}, begin, end, info);
}

auto Sema::convert_vector(Ex source, QualType destination, u32 begin, u32 end, u32 type_at) -> Ex {
  if (!source.ok()) return {NodeId::none, begin, end};
  const QualType from = types().referee(source.type());
  const bool source_dependent = has_proven_dependent_type(source) || types().is_dependent(from);
  const bool destination_dependent = types().is_dependent(destination);
  // GCC and Clang need an integer or floating vector on both sides, and ycxx has none (#2800), so
  // a known operand or destination type is an error. Clang says so in a template's definition;
  // GCC waits for an instantiation, which a discarded branch of `if constexpr` never has
  // (docs/compatibility.toml, `convertvector-template-definition`).
  const bool defer = compatibility() == ast::Compatibility::gcc && in_template_definition();
  if (!defer && (!source_dependent || !destination_dependent)) {
    diag(source_dependent ? type_at : source.begin, Diag::convertvector_unsupported, source_dependent ? destination : from);
    return {NodeId::none, begin, end};
  }
  // Each instantiation analyses it again with the types known; libycxx's `<simd>` without vector
  // chunks keeps every use in a discarded branch.
  return dependent_node({source}, begin, end, destination_dependent ? std::nullopt : std::optional(destination),
                        ValueCategory::prvalue, destination_dependent ? expr_flag::type_dependent : u8(0));
}

auto Sema::offset_of(QualType t, NameId name, u32 begin, u32 end, u32 name_at) -> Ex {
  QualType size = builtin(w_->target.size_type);
  if (types().is_dependent(t)) return dependent_node({}, begin, end, size);
  Ex fail{NodeId::none, begin, end};
  EntityId cls = types().is_class(t) ? types().class_of(t) : EntityId::none;
  const ClassRec* record = cls != EntityId::none ? class_rec(cls) : nullptr;
  if (!record) {
    diag(begin, Diag::offsetof_type, t);
    return fail;
  }
  auto member = direct_member(cls, *record, name);
  // A base's member, as one named by a using-declaration, is not offset in `record` (#1425).
  if (!member || !member->field || member->via != EntityId::none) {
    diag(name_at, Diag::offsetof_member, name, t);
    return fail;
  }
  const EntityId accessed = member->anonymous.empty() ? member->field->entity : member->anonymous.front().field->entity;
  if (!check_access(cls, accessed, name, name_at)) return fail;
  if (member->field->bit_width != 0) {
    diag(name_at, Diag::offsetof_bit_field);
    return fail;
  }
  const auto uncertain = q_->uncertain_object_layouts();
  std::set<EntityId> checked;
  auto ordinary = [&](this const auto& self, EntityId c) -> bool {
    if (!checked.insert(c).second) return true;
    const ClassRec* r = class_rec(c);
    if (!r || !r->bases.empty() || r->closure || uncertain.contains(c) || q_->class_layout_uncertain(c)) return false;
    return std::ranges::all_of(r->fields, [&](const FieldRec& f) {
      const QualType field = types().innermost_array_element(f.type);
      return r->access_of(f.entity) == r->access_of(r->fields.front().entity) && !types().is_reference(field) &&
             (!types().is_class(field) || self(types().class_of(field))) &&
             (!types().is_enum(field) || !uncertain.contains(types().enum_of(field)));
    });
  };
  bool overflow = false;
  auto layout = ordinary(cls) ? class_layout(cls, &overflow) : std::nullopt;
  if (!layout) {
    if (overflow) diag(begin, Diag::record_too_large);
    else diag(begin, Diag::offsetof_layout, t);
    return fail;
  }
  // A variant member of an anonymous union is at the union's offset and its own in the union.
  u64 offset = 0;
  for (const Found::Hop& hop : member->anonymous) {
    offset += layout->offsets[hop.index];
    layout = class_layout(types().class_of(hop.field->type), &overflow);
    if (!layout) {
      diag(begin, Diag::offsetof_layout, t);
      return fail;
    }
  }
  offset += layout->offsets[member->index];
  return literal(size, w_->values.integer(size, offset), ValueCategory::prvalue, begin, end);
}

auto Sema::place_of(QualType t, bool* overflow, bool ignore_size_limit) -> std::optional<ast::Placed> {
  TypeRec r = types().rec(t);
  switch (r.kind) {
  case TypeKind::builtin:
    if (!w_->target.has(r.builtin) || r.builtin == Builtin::void_) return std::nullopt;
    return ast::scalar_placed(w_->target[r.builtin].size, w_->target[r.builtin].align);
  case TypeKind::pointer:
  case TypeKind::reference: return ast::scalar_placed(w_->target.pointer_size, w_->target.pointer_align);  // a reference member's
  case TypeKind::member_pointer: {
    ast::BuiltinLayout l = ast::member_pointer_layout(w_->target, types().is_function(r.inner));
    return ast::scalar_placed(l.size, l.align);
  }
  case TypeKind::bit_int: {
    ast::BuiltinLayout l = ast::bitint_layout(w_->target, r.bitint_width);
    return ast::scalar_placed(l.size, l.align);
  }
  case TypeKind::complex: {
    auto elem = place_of(r.inner, overflow, ignore_size_limit);
    if (!elem) return std::nullopt;
    return ast::scalar_placed(elem->size * 2, elem->align);
  }
  case TypeKind::enum_:
    return is_complete(t) && !deferred_enum_layout(t) ? place_of(underlying_of(t), overflow, ignore_size_limit) : std::nullopt;
  case TypeKind::array: {
    if (r.bound_value == ConstId::none) return std::nullopt;
    auto e = place_of(r.inner, overflow, ignore_size_limit);
    if (!e) return std::nullopt;
    const u64 limit = ignore_size_limit ? std::numeric_limits<u64>::max() : max_array_bytes();
    ast::Placed p = ast::array_placed(*e, r.bound, limit);
    if (p.overflow) {
      if (overflow) *overflow = true;
      return std::nullopt;
    }
    return p;
  }
  case TypeKind::class_: {
    auto l = class_layout(types().class_of(t), overflow, ignore_size_limit);
    if (!l) return std::nullopt;
    return l->placed;
  }
  default: return std::nullopt;  // void, functions
  }
}

auto Sema::record_layout(const ClassRec& c, EntityId ce, bool* overflow, bool ignore_size_limit) -> std::optional<ast::RecordLayout> {
  if (c.clang_weak_alignment) return std::nullopt;
  if (c.virtual_layout_unsupported && c.peer_virtual_layout == PeerVirtualLayout::none &&
      c.peer_automatic_primary_base == EntityId::none) return std::nullopt;
  std::vector<ast::Placed> bases, places;
  for (const BaseRec& b : c.bases) {
    if (b.cls == c.peer_automatic_primary_base) {
      bases.push_back(ast::scalar_placed(w_->target.pointer_size, w_->target.pointer_align));
    } else {
      auto m = place_of(types().class_type(b.cls), overflow, ignore_size_limit);
      if (!m) return std::nullopt;
      bases.push_back(*m);
    }
  }
  // Unnamed bit-fields take their place in the layout, but get no offsets.
  auto unnamed = c.unnamed_bit_fields.begin();
  auto unnamed_before = [&](std::size_t before) {
    for (; unnamed != c.unnamed_bit_fields.end() && unnamed->before == before; ++unnamed) {
      auto m = place_of(unnamed->type, overflow, ignore_size_limit);
      if (!m) return false;
      places.push_back(ast::unnamed_bit_field_placed(*m, w_->target, compatibility(), unnamed->bit_width,
                                                     unnamed->wide_bit_width));
    }
    return true;
  };
  for (std::size_t i = 0; i < c.fields.size(); ++i) {
    const FieldRec& f = c.fields[i];
    if (!unnamed_before(i)) return std::nullopt;
    auto m = place_of(f.type, overflow, ignore_size_limit);
    if (!m) return std::nullopt;
    m->bit_width = f.bit_width;
    m->wide_bit_width = f.wide_bit_width;
    if (f.wide_bit_width)
      m->wide_bit_alignment = ast::over_width_bit_field_alignment(w_->target, compatibility(), f.wide_bit_width);
    m->potentially_overlapping = f.no_unique_address;
    m->align = std::max(m->align, u64(f.explicit_alignment));
    places.push_back(*m);
  }
  if (!unnamed_before(c.fields.size())) return std::nullopt;
  const bool dynamic_root = c.dynamic && !c.dynamic->primary_base;
  const ast::Target* root = c.peer_virtual_layout == PeerVirtualLayout::root || dynamic_root ? &w_->target : nullptr;
  const u64 limit = ignore_size_limit ? std::numeric_limits<u64>::max() : max_record_bytes();
  ast::RecordLayout layout;
  if (const auto& v = c.vbase_layout) {
    std::vector<ast::Placed> virtuals;
    for (EntityId b : v->virtual_bases) {
      auto m = place_of(types().class_type(b), overflow, ignore_size_limit);
      if (!m) return std::nullopt;
      virtuals.push_back(*m);
    }
    std::vector<std::int32_t> direct;
    for (const BaseRec& b : c.bases)
      direct.push_back(b.virtual_ ? std::int32_t(std::ranges::find(v->virtual_bases, b.cls) - v->virtual_bases.begin()) : -1);
    layout = ast::virtual_base_record_layout(bases, v->nonvirtual, virtuals, direct, places, std::to_underlying(ce),
                                             v->vptr ? &w_->target : nullptr, c.explicit_alignment, limit,
                                             v->primary_virtual_index(), v->embedded_virtual_bases);
  } else if (c.dynamic && c.dynamic->primary_base && c.dynamic->primary != 0) {
    // Itanium §2.4: the primary base first, at offset zero, then the others in declaration order.
    std::vector<u32> order;
    order.reserve(c.bases.size());
    order.push_back(c.dynamic->primary);
    for (u32 i = 0; i < c.bases.size(); ++i)
      if (i != c.dynamic->primary) order.push_back(i);
    const std::vector<std::int32_t> direct(c.bases.size(), -1);
    layout = ast::virtual_base_record_layout(bases, order, {}, direct, places, std::to_underlying(ce), nullptr,
                                             c.explicit_alignment, limit);
  } else {
    layout = ast::record_layout(bases, places, c.union_, c.pod, std::to_underlying(ce), root, c.explicit_alignment, limit);
  }
  if (layout.overflow) {
    if (overflow) *overflow = true;
    return std::nullopt;
  }
  return layout;
}

auto Sema::deduce_placeholder(QualType t, Ex e, u32 at_, QualType* replaced) -> std::optional<QualType> {
  if (!e.ok()) return std::nullopt;
  if (dependent(e)) {
    if (replaced) *replaced = builtin(Builtin::dependent);
    return builtin(Builtin::dependent);
  }
  const bool was_parenthesized = is_parenthesized(e);
  // An explicit template-id can select a single specialization without a target type
  // ([over.over], [temp.deduct.funcaddr]). Keep other overload sets for the diagnostic below.
  if (auto set = address_set(e); set && explicit_args_.contains(std::to_underlying(set->name.id))) {
    if (is_bound_member(set->name)) {
      e = resolve_decltype_operand(e, at_);
    } else {
      e = resolve_address(e, *set, std::nullopt, at_);
    }
    if (!e.ok()) return std::nullopt;
  }
  // An overload set of functions, none a template: trial deduction from each member whose
  // constraints are satisfied, a result only when they all agree ([temp.deduct.call]/6.2).
  // Members that differ only in their trailing requires-clauses can (#1417).
  std::optional<QualType> overload_argument;
  if (auto set = address_set(e); set && types().kind(t) == TypeKind::placeholder && !set->decls->empty()) {
    if (types().rec(t).decltype_auto) {
      e = resolve_decltype_operand(e, at_);
      if (!e.ok()) return std::nullopt;
    } else {
      bool templates_in_set = false, disagree = false;
      for (const ast::DeclSema& d : *set->decls) {
        if (d.flags & decl_flag::template_) templates_in_set = true;
        if (templates_in_set || !constraints_satisfied(d) || types().has_placeholder(types().rec(d.type).inner)) continue;
        const QualType ft = types().canonical(d.type);
        if (overload_argument && *overload_argument != ft) disagree = true;
        overload_argument = ft;
      }
      if (templates_in_set || disagree) overload_argument.reset();
      if (overload_argument && set->address) overload_argument = types().pointer(*overload_argument);
    }
  }
  if (overload_argument) {
    Templates tm = templates();
    const u16 depth = u16(template_scopes.size());
    Bindings invent;
    invent.placeholder = types().template_param(depth, 0);
    std::vector<std::optional<TemplateArg>> out(1);
    if (auto p0 = tm.substitute(t, invent)) {
      auto [p, a, allow] = tm.call_pair(*p0, ArgShape{*overload_argument, !types().is_pointer(*overload_argument)}, depth);
      if (tm.deduce(p, a, depth, out, allow) && out[0]) {
        Bindings deduced;
        deduced.placeholder = out[0]->type;
        if (replaced) *replaced = out[0]->type;
        if (auto r = tm.substitute(t, deduced)) return *r;
      }
    }
  }
  // Any other overload set, or its address, deduces nothing ([temp.deduct.call]/6); a
  // template-id naming one specialization is not resolved yet (#335).
  if (types().is(e.type(), Builtin::overload_set) || is_bound_member(e) ||
      (types().is_pointer(e.type()) && types().is(types().pointee(e.type()), Builtin::overload_set))) {
    diag(at_, Diag::auto_deduction_failed, t, e.type());
    return std::nullopt;
  }
  if (types().kind(t) == TypeKind::placeholder && types().rec(t).decltype_auto) {
    if (Types::cv(types().canonical(t)) != Cv::none) {  // [dcl.type.auto.deduct]/5: the placeholder alone
      diag(at_, Diag::decltype_auto_alone);
      return std::nullopt;
    }
    // `decltype(auto) x = (y);`: the parenthesized expression's ([dcl.type.auto.deduct]/5).
    QualType r = decltype_of(e, was_parenthesized);
    if (replaced) *replaced = r;
    return r;
  }
  if (types_has_decltype_auto(t)) {
    diag(at_, Diag::decltype_auto_alone);
    return std::nullopt;
  }
  // `auto x = f();` of a void `f` deduces void, which the declaration then rejects.
  if (types().is_void(e.type()) && types().kind(t) == TypeKind::placeholder) {
    if (replaced) *replaced = e.type();
    return types().add_cv(e.type(), Types::cv(t));
  }
  if (types().is(e.type(), Builtin::overload_set) || is_bound_member(e) || types().is_void(e.type())) {
    diag(at_, Diag::auto_deduction_failed, t, e.type());
    return std::nullopt;
  }
  Templates tm = templates();
  const u16 depth = u16(template_scopes.size());
  Bindings invent;
  invent.placeholder = types().template_param(depth, 0);
  auto p0 = tm.substitute(t, invent);
  std::vector<std::optional<TemplateArg>> out(1);
  if (p0) {
    auto [p, a, allow] = tm.call_pair(*p0, ArgShape{e.type(), e.cat() == ValueCategory::lvalue}, depth);
    if (tm.deduce(p, a, depth, out, allow) && out[0]) {
      Bindings deduced;
      deduced.placeholder = out[0]->type;
      if (replaced) *replaced = out[0]->type;
      if (auto r = tm.substitute(t, deduced)) return *r;
    }
  }
  diag(at_, Diag::auto_deduction_failed, t, e.type());
  return std::nullopt;
}

auto Sema::array_binding(QualType declared, Ex source, u64 names, u32 at_) -> std::optional<std::pair<QualType, Ex>> {
  if (!source.ok()) return std::nullopt;
  QualType array = source.type();
  if (dependent(source) || !types().is_array(array)) {
    diag(at_, Diag::binding_unsupported_type, array);
    return std::nullopt;
  }
  if (!require_complete(array, at_)) return std::nullopt;
  if (u64 bound = types().rec(array).bound; names != bound) {
    diag(at_, Diag::binding_arity, names, bound);
    return std::nullopt;
  }
  QualType leaf = array;
  while (types().is_array(leaf)) leaf = types().rec(leaf).inner;
  if (!types().is_scalar(leaf) || types().is_member_pointer(leaf)) {
    diag(at_, Diag::binding_unsupported_type, array);
    return std::nullopt;
  }
  if (types().is_reference(declared)) {
    auto ref = deduce_placeholder(declared, source, source.begin);
    if (!ref) return std::nullopt;
    Ex init = bind_reference(source, *ref, source.begin, true);
    if (!init.ok()) return std::nullopt;
    return std::pair{*ref, init};
  }
  const auto original = compatibility() == ast::Compatibility::spec ? object_unqualified(array) : array;
  QualType type = types().add_cv(original, Types::cv(declared));
  if (!source.glvalue()) source = materialize(source, array, false);
  return std::pair{type, convert_node(source, ast::ConversionKind::array_copy, type)};
}

auto Sema::check_binding_lifetime(Ex e, bool unsupported_path, std::optional<u32> forbidden_at,
                                  Diag forbidden) -> bool {
  auto check = [&](Child child, bool unsupported = false) {
    return check_binding_lifetime({child.id, e.begin + child.at, e.end, {}}, unsupported_path || unsupported,
                                  forbidden_at, forbidden);
  };
  if (auto m = as<ast::Materialize>(e)) {
    if (forbidden_at) {
      diag(*forbidden_at, forbidden);
      return false;
    }
    if (unsupported_path) {
      diag(e.begin, Diag::binding_temporary_lifetime);
      return false;
    }
    return !types().is_class(m->info.type) || check_binding_destructor(m->info.type, e.begin);
  }
  if (auto p = as<ast::Paren>(e)) return check(p->operand);
  if (auto m = as<ast::Member>(e); m && !m->arrow && !m->reference) return check(m->object);
  if (auto c = as<ast::ImplicitConversion>(e); c &&
      (c->conversion == ast::ConversionKind::derived_to_base || c->conversion == ast::ConversionKind::base_to_derived ||
       c->conversion == ast::ConversionKind::qualification ||
       (c->conversion == ast::ConversionKind::reinterpret && c->info.category != ValueCategory::prvalue)))
    return check(c->operand);
  if (auto b = as<ast::OrderedBinary>(e)) {
    if (b->op == ast::OrderedOp::dot_star) return check(b->lhs);
    if (b->op == ast::OrderedOp::comma) return check(b->rhs);
  }
  if (auto c = as<ast::Conditional>(e)) return check(c->then_, true) && check(c->else_, true);
  if (auto s = as<ast::Subscript>(e)) {
    Ex base{s->base.id, e.begin + s->base.at, e.end, {}};
    if (auto c = as<ast::ImplicitConversion>(base); c && c->conversion == ast::ConversionKind::array_to_pointer)
      return check_binding_lifetime({c->operand.id, base.begin + c->operand.at, e.end, {}}, true, forbidden_at, forbidden);
  }
  return true;
}

auto Sema::tuple_size_of(QualType type, u32 at_) -> std::optional<TupleSize> {
  auto tmpl = std_class_template("tuple_size");
  if (!tmpl) return std::nullopt;
  const TemplateArg arg = templates().type_arg(type);
  auto size = class_template_id(*tmpl, std::span(&arg, 1), at_);
  if (!size) return TupleSize{.failed = true};  // a diagnosed template-id error
  if (!types().is_class(*size) || !is_complete(*size)) return std::nullopt;
  const auto value = find_member(types().class_of(*size), ins().names.intern("value"));
  if (!value) return std::nullopt;
  auto unusable = [&] {
    diag(at_, Diag::binding_tuple_size, type);
    return TupleSize{.failed = true};
  };
  const ClassRec* owner = class_rec(value->owner);
  if (value->ambiguous || !value->member || !value->member->is_static || value->member->is_function || !owner ||
      owner->access_of(value->member->entity) != ast::Access::public_ ||
      !types().is_integral(value->member->type))
    return unusable();
  Ex e = static_member(value->owner, value->member->entity, value->member->type, at_, at_);
  if (!e.ok()) return TupleSize{.failed = true};
  const QualType size_type = builtin(w_->target.size_type);
  const auto constant = constant_probe_value(convert(e, size_type, at_), /*runtime_invariant=*/true);
  if (!constant || !ins().values.is<ast::VInt>(*constant)) return unusable();
  const auto bits = ast::int_bits(ins(), *constant);
  if (bits.hi) return unusable();
  return TupleSize{.size = bits.lo};
}

auto Sema::tuple_binding_element(u32 hidden, QualType object, u64 i, u32 begin, u32 end) -> std::optional<TupleElement> {
  const QualType size_type = builtin(w_->target.size_type);
  const TemplateArg index = templates().value_arg(size_type, w_->values.integer(size_type, i));
  // Ti: std::tuple_element<i, E>::type.
  auto missing = [&] {
    diag(begin, Diag::binding_tuple_element, i, object);
    return std::nullopt;
  };
  auto tmpl = std_class_template("tuple_element");
  if (!tmpl) return missing();
  const std::array args{index, templates().type_arg(object)};
  auto holder = class_template_id(*tmpl, args, begin);
  if (!holder) return std::nullopt;
  if (!types().is_class(*holder) || !require_complete(*holder, begin)) return std::nullopt;
  auto element = member_type(types().class_of(*holder), ins().names.intern("type"));
  if (!element || types().is_void(*element)) return missing();
  // e: an lvalue when the hidden variable is an lvalue reference, an xvalue otherwise.
  const QualType hidden_type = locals_[hidden].type;
  Ex e = local_ref(hidden, begin, end);
  if (!types().is_reference(hidden_type) || types().rec(hidden_type).rvalue_ref)
    e = convert_node(e, ast::ConversionKind::qualification, e.type(), ValueCategory::xvalue);
  const NameId get = ins().names.intern("get");
  // Class member access lookup of `get` decides between the member and the free function.
  bool member_get = false;
  if (auto found = find_member(types().class_of(object), get); found && found->member && found->member->is_function)
    for (const MemberDeclRec* m : member_functions(found->owner, get)) {
      if (!m->is_template) continue;
      auto td = q_->template_decl(m->entity);
      if (!td) continue;
      const auto ps = ins().seqs.elements(td->template_params);
      if (!ps.empty() && ps.front().kind == TemplateArgKind::value) member_get = true;
    }
  Ex init;
  if (member_get) {
    Ex callee = member(e, false, get, end, begin, begin);
    explicit_template_args(callee, {index});
    init = call(callee, {}, end, end);
  } else {
    ExprInfo info{builtin(Builtin::dependent), ValueCategory::lvalue, 0};
    Ex callee = node(ast::DepName{info, get}, begin, end, info);
    explicit_template_args(callee, {index});
    init = call(callee, {e}, end, end, begin);
  }
  if (!init.ok()) return std::nullopt;
  return TupleElement{init, *element};
}

auto Sema::class_binding(QualType declared, const Ex& source, std::optional<u64> names, u32 at_) -> std::optional<ClassBinding> {
  if (!source.ok()) return std::nullopt;
  if (dependent(source)) {
    diag(at_, Diag::binding_unsupported_type, source.type());
    return std::nullopt;
  }
  auto type = deduce_placeholder(declared, source, source.begin);
  if (!type) return std::nullopt;
  QualType object = types().referee(*type);
  auto checked_hidden = [&] {
    if (!types().is_reference(*type) || !source.glvalue()) return check_binding_destructor(object, at_);
    return check_binding_lifetime(source);
  };
  if (auto tuple = tuple_size_of(object, at_)) {
    if (tuple->failed) return std::nullopt;
    if (names && *names != tuple->size) {
      diag(at_, Diag::binding_tuple_arity, *names, object, tuple->size);
      return std::nullopt;
    }
    if (!checked_hidden()) return std::nullopt;
    return ClassBinding{.type = *type, .tuple = true};
  }
  if (!require_complete(object, at_) || !require_supported_virtual_layout(object, at_)) return std::nullopt;
  EntityId entity = types().class_of(object);
  const ClassRec* derived = class_rec(entity);
  if (!derived || derived->union_ || derived->closure || derived->layout_requires_virtual_support) {
    diag(at_, Diag::binding_unsupported_type, object);
    return std::nullopt;
  }
  // [dcl.struct.bind]/6: E's non-static data members are all direct members of E or of one
  // unambiguous base class of E; the bindings name that class's members.
  std::vector<EntityId> owners;
  const auto collect = [&](this auto&& self, EntityId c) -> bool {
    const ClassRec* r = class_rec(c);
    if (!r || r->union_) return false;
    if (!r->fields.empty() && !std::ranges::contains(owners, c)) owners.push_back(c);
    return std::ranges::all_of(r->bases, [&](const BaseRec& b) { return self(b.cls); });
  };
  if (!collect(entity)) {
    diag(at_, Diag::binding_unsupported_type, object);
    return std::nullopt;
  }
  if (owners.size() > 1) {
    diag(at_, Diag::binding_members_in_bases, object);
    return std::nullopt;
  }
  const EntityId owner = owners.empty() ? entity : owners.front();
  if (owner != entity) {
    int paths = 0;
    const auto path = base_path(entity, owner, paths);
    if (!check_base_path(object, owner, path, paths, at_)) return std::nullopt;
  }
  const ClassRec* record = class_rec(owner);
  if (names && *names != record->fields.size()) {
    diag(at_, Diag::binding_member_arity, *names, object, u64(record->fields.size()));
    return std::nullopt;
  }
  for (const FieldRec& field : record->fields) {
    if (field.name == no_name()) {
      diag(at_, Diag::binding_unsupported_type, object);
      return std::nullopt;
    }
    if (record->access_of(field.entity) != ast::Access::public_) {
      diag(at_, Diag::binding_member_access, field.name);
      return std::nullopt;
    }
    if (field.bit_width) {
      diag(at_, Diag::binding_bit_field, field.name);
      return std::nullopt;
    }
  }
  if (!checked_hidden()) return std::nullopt;
  return ClassBinding{.type = *type, .record = record};
}

auto Sema::to_base(Ex e, EntityId b, u32 at_, bool binding_lvalue_reference, bool check_access) -> Ex {
  if (!e.ok()) return e;
  bool pointer = types().is_pointer(e.type());
  QualType ct = pointer ? types().pointee(e.type()) : e.type();
  Cv cv = Types::cv(ct);
  int paths = 0;
  auto path = base_path(types().class_of(ct), b, paths);
  if (!check_base_path(ct, b, path, paths, at_, check_access)) return {NodeId::none, e.begin, e.end};
  if (unevaluated == 0) {
    const auto* from = class_rec(types().class_of(ct));
    // A marked automatic object's primary-base edge is available for direct reference binding.
    const bool peer_base = from && path->size() == 1 &&
                           ((from->peer_virtual_layout == PeerVirtualLayout::primary_base &&
                             (pointer || peer_object_lvalue(e))) ||
                            (binding_lvalue_reference && from->peer_automatic_primary_base == b &&
                             default_constructed_peer_object(e)));
    if (!peer_base && !require_supported_virtual_layout(ct, at_)) return {NodeId::none, e.begin, e.end};
  }
  for (EntityId step : *path) {
    QualType st = types().add_cv(types().class_type(step), cv);
    ExprInfo info{pointer ? types().pointer(st) : st, pointer ? ValueCategory::prvalue : e.cat(), 0};
    e = node(ast::ImplicitConversion{info, ast::ConversionKind::derived_to_base, step, at(e, e.begin)}, e.begin, e.end, info);
  }
  return e;
}

auto Sema::ordinary_binary_choice(NameId name, std::span<const Ex> operands, std::span<const ast::DeclSema> nonmembers) -> OrdinaryOperatorChoice {
  const NameId conversion = ins().names.intern(lex::conversion_function_name);
  for (const Ex& operand : operands) {
    const QualType type = types().referee(operand.type());
    if (operand.info.bit_width || Types::is_volatile(types().canonical(type))) return {};
    if (types().is_arithmetic(type)) continue;
    if (!types().is_class(type)) return {};
    const EntityId entity = types().class_of(type);
    const auto& owner = w_->entities.rec(entity);
    const auto* record = class_rec(entity);
    if (owner.kind != EntityKind::class_ || owner.templ != EntityId::none || !record || !record->bases.empty() ||
        std::ranges::contains(record->members, conversion, &MemberDeclRec::name))
      return {};
  }
  const Ex& lhs = operands[0];
  const Ex& rhs = operands[1];
  const auto argument_rank = [&](const Ex& operand, QualType parameter) -> std::optional<Ics> {
    const QualType source = types().referee(operand.type());
    const QualType target = types().referee(parameter);
    const bool same_type = same_unqualified(source, target);
    if (types().is_class(target) && !same_type) {
      if (has_user_ctors(target)) return std::nullopt;
      return Ics{};
    }
    // The class-operand check excludes conversion functions and base conversions.
    if (types().is_class(source) && !same_type) return Ics{};
    // Pointer qualification and conversions that bind a reference to a temporary
    // of a different type need additional sequence ordering.
    if ((!same_type && !types().is_arithmetic(target)) ||
        Types::is_volatile(types().canonical(target)) ||
        (types().is_reference(parameter) && !same_type))
      return std::nullopt;
    return ics(operand, parameter);
  };
  struct Ranked {
    std::array<Ics, 2> conversions;
    const ast::DeclSema* nonmember;
  };
  std::vector<Ranked> viable;
  for (const auto& nonmember : nonmembers) {
    const TypeRec function = types().rec(nonmember.type);
    if (!function.variadic && function.params.size() == 1) continue;  // the unary overload
    if ((nonmember.flags & decl_flag::template_) || function.variadic || function.params.size() != 2) return {};
    const auto left = argument_rank(lhs, function.params[0]);
    if (!left) return {};
    if (!left->viable) continue;
    const auto right = argument_rank(rhs, function.params[1]);
    if (!right) return {};
    if (right->viable) viable.push_back({{*left, *right}, &nonmember});
  }
  if (viable.empty()) return {};
  for (const auto* member : member_functions(types().class_of(types().referee(lhs.type())), name)) {
    const TypeRec function = types().rec(member->type);
    if (!function.variadic && function.params.empty()) continue;  // the unary overload
    if (member->is_static || member->is_template || function.variadic || function.params.size() != 1 ||
        function.fn_ref != ast::RefQual::none || (function.fn_cv != Cv::none && function.fn_cv != Cv::const_))
      return {};
    const Ics receiver = implicit_object_rank(function, object_cv(lhs.type()), lhs.cat() != ValueCategory::lvalue);
    if (!receiver.viable) continue;
    const auto right = argument_rank(rhs, function.params[0]);
    if (!right) return {};
    if (right->viable) viable.push_back({{receiver, *right}, nullptr});
  }
  for (const auto& candidate : viable)
    if (std::ranges::all_of(viable, [&](const Ranked& other) {
          return &candidate == &other || better_conversions(candidate.conversions, other.conversions).value_or(false);
        }))
      return {candidate.nonmember};
  return {.ambiguous = true};
}

auto Sema::joint_operator_choice(NameId name, std::span<const Ex> operands, std::span<const ast::DeclSema> nonmembers,
                                 u32 op_at) -> JointOperatorChoice {
  using Kind = JointOperatorChoice::Kind;
  if (operands.size() != 2 || nonmembers.empty() || std::ranges::any_of(operands, [&](const Ex& e) { return is_braced(e); }))
    return {};
  const Ex& object = operands[0];
  const QualType lt = types().referee(object.type());
  if (!types().is_class(lt)) return {};
  const auto found = find_member(types().class_of(lt), name);
  if (!found || !found->member || !found->member->is_function || found->ambiguous) return {};
  const std::array shapes{argument_shape(operands[0]), argument_shape(operands[1])};
  std::vector<Candidate> cands;
  std::vector<const ast::DeclSema*> decls;  // a non-member candidate's declaration, null for a member
  std::deque<ast::DeclSema> patterns;
  Templates t = templates_for_use(op_at);
  // A function template contributes the specialization deduction gives, if its constraints are
  // satisfied ([temp.over]/1, [temp.deduct.general]/5).
  const auto specialize = [&](const ast::DeclSema& td, std::span<const ArgShape> from,
                              std::span<const NodeId> defaults) -> std::optional<std::pair<EntityId, QualType>> {
    auto targs = t.deduce_call(td, from, {}, defaults);
    if (!targs) return std::nullopt;
    if (td.constraints != ConstId::none) {
      std::vector<ast::TemplateParamSema> ps = ins().seqs.elements(td.template_params);
      auto nf = t.substitute_for_satisfaction(td.constraints, Bindings::of(ps.empty() ? 0 : ps[0].depth, *targs));
      auto sat = nf ? q_->satisfied(*nf) : std::optional<bool>(false);
      if (sat && !*sat) return std::nullopt;
    }
    auto st = t.specialization_type(td, *targs);
    if (!st) return std::nullopt;
    return std::pair{specialization(td, *targs, *st), *st};
  };
  for (const MemberDeclRec* m : member_functions(found->owner, name)) {
    if (m->is_static || m->explicit_object || !m->head.empty()) return {};
    if (!m->is_template) {
      if (m->ineligible || !trailing_constraints_satisfied(m->constraints)) continue;
      cands.push_back({m->entity, m->type, false, m->is_deleted, nullptr, m->defaults});
      cands.back().constraints = m->constraints;
      decls.push_back(nullptr);
      continue;
    }
    auto tmpl = q_->template_decl(m->entity);
    if (!tmpl) return {};
    const ast::DeclSema& td = patterns.emplace_back(*tmpl);
    auto s = specialize(td, std::span(shapes).subspan(1), m->defaults);
    if (!s) continue;
    cands.push_back({s->first, s->second, false, m->is_deleted, &td, m->defaults});
    decls.push_back(nullptr);
  }
  for (const ast::DeclSema& d : nonmembers) {
    const bool deleted = (d.flags & decl_flag::deleted) != 0;
    if (!(d.flags & decl_flag::template_)) {
      const ConstId constraints = trailing_constraints(d);
      if (!trailing_constraints_satisfied(constraints)) continue;
      cands.push_back(non_template_call_candidate(d, false));
      cands.back().constraints = constraints;
      decls.push_back(&d);
      continue;
    }
    auto s = specialize(d, shapes, found_defaults(d));
    if (!s) continue;
    cands.push_back({s->first, s->second, true, deleted, &d, found_defaults(d)});
    decls.push_back(&d);
  }
  if (cands.empty()) return {Kind::no_viable};
  const auto chosen = resolve(cands, operands, op_at, name, object_cv(lt), std::nullopt, {},
                              object.cat() != ValueCategory::lvalue, /*defer_no_viable=*/true,
                              base_depth(lt, types().class_type(found->owner)));
  if (!chosen) return {chosen.error() == OverloadFailure::no_viable ? Kind::no_viable : Kind::failed};
  if (!decls[*chosen]) return {Kind::member};
  return {Kind::nonmember, decls[*chosen]};
}

auto Sema::overloaded(std::string_view op, std::vector<Ex> operands, u32 begin, u32 end, u32 op_at, bool rank_failed_member) -> std::optional<Ex> {
  auto user_type = [&](const Ex& e) {
    QualType t = types().referee(e.type());
    return types().is_class(t) || types().is_enum(t);
  };
  if (std::ranges::none_of(operands, user_type) || any_dependent(operands)) return std::nullopt;
  NameId name = ins().names.intern(std::string("operator") + std::string(op));
  std::size_t n = diag_count();
  std::optional<Ex> ref_qualified_member;
  bool member_only_failure = false;
  const bool binary = operands.size() == 2 && std::ranges::contains(binary_spellings, op);
  QualType lt = types().referee(operands[0].type());
  // [temp.dep.candidate]: an operand that was dependent also finds what is associated with its
  // type at the point of instantiation.
  const bool instantiated = !binary && q_->dependent_call(op_at);
  bool unary_friends = false;
  if (operands.size() == 1 && types().is_class(lt))
    for (const bool at_instantiation : {false, true}) {
      if (at_instantiation && !instantiated) continue;
      const auto associations = adl_associations(operands, at_instantiation, /*ordinary_call=*/!at_instantiation);
      for_each_associated_friend(associations, name, at_instantiation, [&](const ast::DeclSema& d) {
        unary_friends |= types().rec(d.type).params.size() == 1;
      });
    }
  const bool enum_only = std::ranges::none_of(operands, [&](const Ex& operand) {
    return types().is_class(types().referee(operand.type()));
  });
  // The non-member candidates ([over.match.oper]/3.2).
  auto set = ordinary_operator_nonmembers(name);
  if (binary) {
    add_operator_adl(set, name, operands, /*at_instantiation=*/false);
    // A class template specialization's hidden friends count too: `__rb_iter`'s `operator==`
    // for `reverse_iterator`'s `__x != y` (#2186).
    const bool ordinary_classes = !enum_only && std::ranges::all_of(operands, [&](const Ex& operand) {
      const QualType type = types().referee(operand.type());
      return !types().is_class(type) || w_->entities.rec(types().class_of(type)).kind == EntityKind::class_;
    });
    if (ordinary_classes && q_->dependent_call(op_at))
      add_operator_adl(set, name, operands, /*at_instantiation=*/true);
  } else {
    add_operator_adl(set, name, operands, /*at_instantiation=*/false);
    if (instantiated) add_operator_adl(set, name, operands, /*at_instantiation=*/true);
  }
  // A binary or compound assignment operator: rank member and non-member candidates as one set
  // ([over.match.oper]/3). Where `joint_operator_choice` does not model the candidates, compound
  // assignment ranks them where `ordinary_binary_choice` models their conversions, and elsewhere
  // the member comes first (#219).
  // The member candidates are what qualified lookup of the operator's name finds in the left
  // operand's class: its own member functions or a base's ([over.match.oper]/3.1,
  // [class.member.lookup]). `member` reports an ambiguous lookup.
  EntityId member_owner = EntityId::none;
  bool member_ambiguous = false;
  if (types().is_class(lt))
    if (const auto found = find_member(types().class_of(lt), name); found && found->member && found->member->is_function) {
      member_owner = found->owner;
      member_ambiguous = found->ambiguous;
    }
  std::optional<ast::DeclSema> compound_choice;
  bool joint_member = false;
  if (operands.size() == 2 && member_owner != EntityId::none && !member_ambiguous &&
      !member_functions(member_owner, name).empty()) {
    using Kind = JointOperatorChoice::Kind;
    const auto joint = joint_operator_choice(name, operands, set, op_at);
    if (joint.kind == Kind::failed) return Ex{NodeId::none, begin, end};
    if (joint.kind == Kind::nonmember) compound_choice = *joint.nonmember;
    joint_member = joint.kind == Kind::member;
    if (joint.kind == Kind::unsupported && !binary && !set.empty()) {
      const auto choice = ordinary_binary_choice(name, operands, set);
      if (choice.ambiguous) {
        diag(op_at, Diag::ambiguous_call, name);
        return Ex{NodeId::none, begin, end};
      }
      if (choice.nonmember) compound_choice = *choice.nonmember;
    }
  }
  if (member_owner != EntityId::none && !unary_friends && !compound_choice)
    if (const ClassRec* c = class_rec(member_owner);
        c && (member_ambiguous || std::ranges::any_of(std::array{std::span(c->members), std::span(c->introduced)} | std::views::join,
                                 [&](const MemberDeclRec& m) {
                                   return m.name == name && m.is_function && (!m.is_static || m.explicit_object);
                                 }))) {
      Ex m = member(operands[0], false, name, operands[0].end, op_at, op_at);
      Ex r = m.ok() ? call(m, std::vector<Ex>(operands.begin() + 1, operands.end()), end, op_at) : m;
      // The member the joint ranking selected is the best among the members too.
      if (joint_member) return Ex{r.id, begin, end, r.info};
      if (r.ok()) {
        auto selected = as<ast::MemberCall>(r);
        if (!selected || types().rec(w_->entities.rec(selected->function).type).fn_ref == ast::RefQual::none)
          return Ex{r.id, begin, end, r.info};
        ref_qualified_member = Ex{r.id, begin, end, r.info};
      } else {
        const auto reported = std::span(*diags_).subspan(n);
        if (std::ranges::any_of(reported, [](const auto& d) { return d.id == diag_id(Diag::not_constant); }))
          return Ex{NodeId::none, begin, end};  // an immediate operand conversion failed ([expr.const])
        member_only_failure = std::ranges::any_of(reported, [](const auto& d) {
          return d.id == diag_id(Diag::deleted_function) || is_overload_ambiguity(d.id) ||
                 d.id == diag_id(Diag::private_member) || d.id == diag_id(Diag::protected_member) ||
                 d.id == diag_id(Diag::ambiguous_member) || d.id == diag_id(Diag::inaccessible_base) ||
                 d.id == diag_id(Diag::ambiguous_base);
        });
        if (member_only_failure && !rank_failed_member) return Ex{NodeId::none, begin, end};
        if (!member_only_failure) truncate_diags(n);
      }
    }
  if (compound_choice) set.assign(1, *compound_choice);
  if (unary_friends) {
    auto found = find_member(types().class_of(lt), name);
    if (found && found->ambiguous) {
      diag(op_at, Diag::ambiguous_member, name, Types::unqualified(lt));
      return Ex{NodeId::none, begin, end};
    }
    struct UnaryCandidate {
      Ics rank;
      QualType target;
      const ast::DeclSema* nonmember;
      bool is_template;
    };
    std::vector<UnaryCandidate> viable;
    Ex object = operands.front();
    auto deduced_type = [&](const ast::DeclSema& pattern, std::span<const ArgShape> shapes,
                            std::span<const NodeId> defaults) -> std::optional<QualType> {
      Templates t = templates();
      auto args = t.deduce_call(pattern, shapes, {}, defaults);
      if (!args) return std::nullopt;
      if (pattern.constraints != ConstId::none) {
        auto params = ins().seqs.elements(pattern.template_params);
        auto constraint = t.substitute_for_satisfaction(pattern.constraints,
                                                         Bindings::of(params.empty() ? 0 : params[0].depth, *args));
        auto satisfied = constraint ? q_->satisfied(*constraint) : std::optional<bool>(false);
        if (satisfied && !*satisfied) return std::nullopt;
      }
      return t.specialization_type(pattern, *args);
    };
    bool nonmember_resolution = false;
    bool ambiguous_base = false;
    bool member_viable = false;
    if (found && found->member && found->member->is_function) {
      const bool rvalue = object.cat() != ValueCategory::lvalue;
      const QualType target = types().class_type(found->owner);
      const int depth = base_depth(lt, target);
      for (const MemberDeclRec* candidate : member_functions(found->owner, name)) {
        // Ranked with the friends, an explicit object parameter is not done yet (#1791).
        if (candidate->explicit_object) {
          diag(op_at, Diag::not_supported, lex::Tk::kw_this);
          return Ex{NodeId::none, begin, end};
        }
        if (candidate->is_static) continue;
        QualType function_type = candidate->type;
        if (candidate->is_template) {
          auto pattern = q_->template_decl(candidate->entity);
          if (!pattern) continue;
          auto specialized = deduced_type(*pattern, {}, candidate->defaults);
          if (!specialized) continue;
          function_type = *specialized;
        }
        auto fn = types().rec(function_type);
        Ics rank = implicit_object_rank(fn, object_cv(lt), rvalue);
        if (!rank.viable || !fn.params.empty()) continue;
        member_viable = true;
        if (depth) {
          rank.rank = 2;  // derived-to-base conversion
          rank.base_depth = depth;
        }
        viable.push_back({rank, target, nullptr, candidate->is_template});
      }
    }
    for (const auto& candidate : set) {
      QualType function_type = candidate.type;
      const bool is_template = (candidate.flags & decl_flag::template_) != 0;
      if (is_template) {
        const std::array shapes{argument_shape(object)};
        auto specialized = deduced_type(candidate, shapes, found_defaults(candidate));
        if (!specialized) continue;
        function_type = *specialized;
      }
      auto fn = types().rec(function_type);
      if (fn.params.size() != 1) continue;
      const QualType parameter = fn.params.front();
      const QualType target = types().referee(parameter);
      // An exact match outranks a repeated-base conversion. Keep the diagnostic for
      // the remaining cases until repeated-base conversions participate in ranking.
      Ex binding_object = object;
      if (binding_object.cat() == ValueCategory::prvalue)
        binding_object.info.category = ValueCategory::xvalue;  // after temporary materialization
      if (types().is_class(target) && types().class_of(target) != types().class_of(lt) &&
          (!types().is_reference(parameter) ||
           (direct_reference_category(binding_object, types().rec(parameter)) &&
            cv_within(object_cv(lt), object_cv(target))))) {
        int paths = 0;
        base_path(types().class_of(lt), types().class_of(target), paths);
        if (paths > 1) {
          ambiguous_base = true;
          continue;
        }
      }
      const auto rank = ics(object, parameter);
      if (!rank.viable) continue;
      nonmember_resolution |= is_template || rank.rank >= Ics::user_defined;
      viable.push_back({rank, target, &candidate, is_template});
    }
    // The call below ranks non-member candidates alone, whatever their conversions and templates.
    const bool nonmembers_only = nonmember_resolution && !member_viable && !ambiguous_base;
    if (ambiguous_base && std::ranges::none_of(viable, [](const UnaryCandidate& c) { return c.rank.rank == 0; })) {
      diag(op_at, Diag::ref_qualified_operator_candidates);
      return Ex{NodeId::none, begin, end};
    }
    if (viable.empty()) return std::nullopt;
    if (!nonmembers_only) {
      auto better_conversion = [&](const UnaryCandidate& left, const UnaryCandidate& right) {
        if (left.rank.base_depth && right.rank.base_depth &&
            types().class_of(left.target) != types().class_of(right.target)) {
          if (base_depth(left.target, right.target)) return true;
          if (base_depth(right.target, left.target)) return false;
          return left.rank.ref && right.rank.ref && left.rank.to_rvalue && right.rank.to_rvalue &&
                 left.rank.rvalue_ref && !right.rank.rvalue_ref;
        }
        return better_ics(left.rank, right.rank);
      };
      // [over.match.best.general]/2: then a non-template before a template specialization.
      auto better = [&](const UnaryCandidate& left, const UnaryCandidate& right) {
        return better_conversion(left, right) ||
               (!left.is_template && right.is_template && !better_conversion(right, left));
      };
      auto winner = viable.begin();
      for (auto candidate = std::next(winner); candidate != viable.end(); ++candidate)
        if (better(*candidate, *winner)) winner = candidate;
      auto undecided = [&](const UnaryCandidate& candidate) {
        return &candidate != &*winner && !better(*winner, candidate);
      };
      if (winner->is_template && std::ranges::any_of(viable, [&](const UnaryCandidate& candidate) {
            return candidate.is_template && undecided(candidate);
          })) {
        diag(op_at, Diag::ref_qualified_operator_candidates);  // partial ordering with a member template
        return Ex{NodeId::none, begin, end};
      }
      if (std::ranges::any_of(viable, undecided)) {
        diag(op_at, Diag::ambiguous_call, name);
        return Ex{NodeId::none, begin, end};
      }
      if (!winner->nonmember) {
        Ex access = member(object, false, name, object.end, op_at, op_at);
        Ex result = access.ok() ? call(access, {}, end, op_at) : access;
        return Ex{result.id, begin, end, result.info};
      }
      const auto selected = *winner->nonmember;
      set.assign(1, selected);
    }
  }
  const auto call_nonmember = [&]() {
    ExprInfo info{builtin(Builtin::overload_set), ValueCategory::lvalue, 0};
    Ex callee = node(ast::DeclRef{info, set.front().entity}, begin, begin, info);
    overloads_[std::to_underlying(callee.id)] = std::move(set);
    return call(callee, std::move(operands), end, op_at, std::nullopt, enum_only);
  };
  if (member_only_failure) {
    if (set.empty()) return Ex{NodeId::none, begin, end};
    const OrdinaryOperatorChoice choice = ordinary_binary_choice(name, operands, set);
    if (choice.ambiguous) {
      truncate_diags(n);
      diag(op_at, Diag::ambiguous_call, name);
      return Ex{NodeId::none, begin, end};
    }
    if (!choice.nonmember) return Ex{NodeId::none, begin, end};
    truncate_diags(n);
    const ast::DeclSema selected = *choice.nonmember;
    set.assign(1, selected);
    const Ex result = call_nonmember();
    // A failure to use the selected function cannot revive a built-in candidate.
    return Ex{result.id, begin, end, result.info};
  }
  if (set.empty()) return ref_qualified_member;
  if (ref_qualified_member && (!binary || q_->dependent_call(op_at))) {
    const auto member_call = as<ast::MemberCall>(*ref_qualified_member);
    if (member_call) {
      const auto& member = w_->entities.rec(member_call->function);
      const auto fn = types().rec(member.type);
      const bool lvalue = operands[0].cat() == ValueCategory::lvalue;
      if (member.scope == types().class_of(lt) && fn.params.size() + 1 == operands.size() &&
          (binary ? fn.fn_ref == ast::RefQual::lvalue && lvalue : (fn.fn_ref == ast::RefQual::lvalue) == lvalue)) {
        const auto object = types().add_cv(types().class_type(member.scope), fn.fn_cv);
        std::vector<Ics> member_ranks{ics(operands[0], lvalue ? types().lvalue_ref(object) : types().rvalue_ref(object))};
        if (operands.size() == 2) member_ranks.push_back(ics(operands[1], fn.params[0]));
        // Keep the existing joint-ranking diagnostic unless the member dominates
        // every viable ordinary non-member candidate.
        if (std::ranges::all_of(member_ranks, &Ics::viable) &&
            std::ranges::all_of(set, [&](const ast::DeclSema& candidate) {
              if (candidate.flags & decl_flag::template_) return false;
              const auto free_fn = types().rec(candidate.type);
              if (free_fn.variadic) return false;
              if (free_fn.params.size() != operands.size()) return true;  // another arity of the operator
              std::vector<Ics> free_ranks;
              for (std::size_t i = 0; i < operands.size(); ++i) free_ranks.push_back(ics(operands[i], free_fn.params[i]));
              return !std::ranges::all_of(free_ranks, &Ics::viable) ||
                     better_conversions(member_ranks, free_ranks).value_or(false);
            }))
          return ref_qualified_member;
      }
    }
  }
  Ex r = call_nonmember();
  if (ref_qualified_member) {
    // Joint ranking is needed when the ref-qualified member competes with
    // at least one viable nonmember candidate.
    bool competing = r.ok();
    for (std::size_t i = n; !competing && i < diags_->size(); ++i)
      competing = (*diags_)[i].id == diag_id(Diag::deleted_function) ||
                  is_overload_ambiguity((*diags_)[i].id) || (*diags_)[i].id == diag_id(Diag::not_constant);
    truncate_diags(n);
    if (!competing) return ref_qualified_member;
    diag(op_at, Diag::ref_qualified_operator_candidates);
    return Ex{NodeId::none, begin, end};
  }
  if (!r.ok()) {
    // A deleted or ambiguous choice makes the expression ill-formed ([over.match.oper]/3,
    // [over.match.best]), and so does a selected candidate whose argument conversion is an
    // immediate invocation that is not constant ([expr.const]); only when no candidate is
    // viable does the built-in operator apply.
    for (std::size_t i = n; i < diags_->size(); ++i)
      if ((*diags_)[i].id == diag_id(Diag::deleted_function) || is_overload_ambiguity((*diags_)[i].id) ||
          (*diags_)[i].id == diag_id(Diag::not_constant))
        return Ex{NodeId::none, begin, end};
    truncate_diags(n);
    return std::nullopt;
  }
  return Ex{r.id, begin, end, r.info};
}

auto Sema::builtin_class_operands(BinOp op, Ex l, Ex r, u32 op_at) -> std::optional<std::pair<Ex, Ex>> {
  using enum BinOp;
  bool integral_only = false;
  switch (op) {
  case mul: case div: case add: case sub: case lt: case gt: case le: case ge: case eq: case ne: break;
  case rem: case bit_and: case bit_xor: case bit_or: case shl: case shr: integral_only = true; break;
  default: return std::nullopt;
  }
  const std::array<Ex, 2> operands{l, r};
  const auto class_operand = [&](const Ex& e) { return types().is_class(types().referee(e.type())); };
  if (std::ranges::none_of(operands, class_operand) || any_dependent(operands)) return std::nullopt;
  // [over.built]/13: every pair of promoted arithmetic types; /17: of promoted integral types.
  std::vector<QualType> promoted;
  for (Builtin b : {Builtin::int_, Builtin::unsigned_int, Builtin::long_, Builtin::unsigned_long, Builtin::long_long,
                    Builtin::unsigned_long_long})
    promoted.push_back(builtin(b));
  if (!integral_only)
    for (Builtin b : {Builtin::float_, Builtin::double_, Builtin::long_double}) promoted.push_back(builtin(b));
  // An argument's conversion: a standard one, or a user-defined one through a conversion
  // function, then the standard conversion of its result to the parameter ([over.best.ics]).
  struct Arg {
    Ics ics;
    std::optional<ConversionChoice> through;
    QualType result;  // the conversion function's result, which [over.match.oper]/11 keeps
  };
  const auto argument = [&](const Ex& e, QualType p) -> std::optional<Arg> {
    if (!class_operand(e)) {
      Ics v = ics(e, p);
      if (!v.viable) return std::nullopt;
      return Arg{v, std::nullopt, p};
    }
    auto choice = select_conversion(e, p, op_at);
    if (!choice || choice->ambiguous) return std::nullopt;
    // A conversion function template's specialization converts to the type it was deduced for.
    const QualType returned = choice->member->is_template ? p : types().rec(choice->member->type).inner;
    const QualType value = types().referee(returned);
    const ValueCategory cat = !types().is_reference(returned)     ? ValueCategory::prvalue
                              : types().rec(returned).rvalue_ref ? ValueCategory::xvalue
                                                                 : ValueCategory::lvalue;
    Ics second = ics(Ex{e.id, e.begin, e.end, ExprInfo{value, cat, 0}}, p);
    if (!second.viable) return std::nullopt;
    return Arg{second, std::move(choice), Types::unqualified(value)};
  };
  // [over.ics.rank]/2, /3.3: a standard conversion sequence before a user-defined one; two
  // user-defined ones by their second standard conversion when they use the same function.
  const auto compare = [this](const Arg& a, const Arg& b) {
    if (a.through.has_value() != b.through.has_value()) return a.through ? 1 : -1;
    if (a.through && a.through->member != b.through->member) return 0;
    return better_ics(a.ics, b.ics) ? -1 : better_ics(b.ics, a.ics) ? 1 : 0;
  };
  struct Candidate {
    std::array<Arg, 2> args;
  };
  std::vector<std::optional<Arg>> lefts, rights;
  for (QualType p : promoted) {
    lefts.push_back(argument(l, p));
    rights.push_back(argument(r, p));
  }
  std::vector<Candidate> viable;
  for (const auto& a : lefts)
    for (const auto& c : rights)
      if (a && c) viable.push_back({{*a, *c}});
  if (viable.empty()) return std::nullopt;
  // [over.match.best.general]/2.1: no argument worse and some argument better.
  const auto better = [&](const Candidate& x, const Candidate& y) {
    bool some = false;
    for (std::size_t i = 0; i < 2; ++i) {
      const int c = compare(x.args[i], y.args[i]);
      if (c > 0) return false;
      some = some || c < 0;
    }
    return some;
  };
  auto winner = viable.begin();
  for (auto c = std::next(winner); c != viable.end(); ++c)
    if (better(*c, *winner)) winner = c;
  for (auto c = viable.begin(); c != viable.end(); ++c)
    if (c != winner && !better(*winner, *c)) {
      diag(op_at, Diag::ambiguous_call, ins().names.intern(std::string("operator") + std::string(binary_spellings[std::to_underlying(op)])));
      return std::pair{Ex{NodeId::none, l.begin, l.end}, r};
    }
  // [over.match.oper]/11: a class operand is converted by its conversion function alone; the
  // second standard conversion is not applied, and the operator is the built-in one.
  std::array<Ex, 2> result = operands;
  for (std::size_t i = 0; i < 2; ++i)
    if (const Arg& a = winner->args[i]; a.through) result[i] = call_conversion(operands[i], *a.through, a.result, op_at);
  return std::pair{result[0], result[1]};
}

auto Sema::rewritten_equality(bool not_equal, Ex l, Ex r, u32 begin, u32 end, u32 op_at) -> std::optional<Ex> {
  if (!types().is_class(types().referee(l.type())) && !types().is_class(types().referee(r.type()))) return std::nullopt;
  auto selected = [&](const Ex& e) {
    if (auto c = as<ast::Call>(e)) return c->function;
    if (auto c = as<ast::MemberCall>(e)) return c->function;
    return EntityId::none;
  };
  // [over.match.oper]/4: a search for `operator!=` finds a corresponding declaration.
  auto suppressed = [&](EntityId f) {
    if (f == EntityId::none) return false;
    const EntityRec& fr = w_->entities.rec(f);
    const TypeRec ft = types().rec(fr.type);
    const NameId ne = ins().names.intern("operator!=");
    auto corresponds = [&](QualType t) {
      const TypeRec g = types().rec(t);
      if (g.params.size() != ft.params.size() || g.fn_cv != ft.fn_cv || g.fn_ref != ft.fn_ref) return false;
      for (std::size_t i = 0; i < g.params.size(); ++i)
        if (types().canonical(g.params[i]) != types().canonical(ft.params[i])) return false;
      return true;
    };
    // A global namespace member's scope is none.
    if (const ClassRec* c = fr.scope == EntityId::none ? nullptr : class_rec(fr.scope))
      return std::ranges::any_of(c->members, [&](const MemberDeclRec& m) {
        return m.name == ne && m.is_function && !m.is_template && corresponds(m.type);
      });
    return std::ranges::any_of(q_->namespace_members(fr.scope, ne), [&](const ast::DeclSema& d) {
      return d.kind == ast::DeclKind::function && !(d.flags & decl_flag::template_) && corresponds(d.type);
    });
  };
  const std::size_t n = diag_count();
  std::optional<Ex> equal;
  if (not_equal) equal = overloaded("==", {l, r}, begin, end, op_at);
  if (equal && equal->ok() && suppressed(selected(*equal))) equal.reset();
  if (!equal) {
    truncate_diags(n);
    equal = overloaded("==", {r, l}, begin, end, op_at);
    if (equal && equal->ok() && suppressed(selected(*equal))) equal.reset();
  }
  if (!equal) {
    truncate_diags(n);
    return std::nullopt;
  }
  if (!equal->ok()) return Ex{NodeId::none, begin, end};
  // [over.match.oper]: the selected function's return type, not the call's, is cv `bool`.
  const EntityId f = selected(*equal);
  const QualType result = f != EntityId::none ? types().rec(w_->entities.rec(f).type).inner : equal->type();
  if (types().is_reference(result) || Types::unqualified(types().canonical(result)) != builtin(Builtin::bool_)) {
    diag(op_at, Diag::rewritten_equality_return, result);
    return Ex{NodeId::none, begin, end};
  }
  if (!not_equal) return Ex{equal->id, begin, end, equal->info};
  return unary(ast::UnaryOp::not_, Ex{equal->id, begin, end, equal->info}, begin, end, op_at);
}

auto Sema::unary(ast::UnaryOp op, Ex e, u32 begin, u32 end, u32 op_at) -> Ex {
  using enum ast::UnaryOp;
  if (!e.ok()) return {NodeId::none, begin, end};
  if (dependent(e)) {
    const bool type_dependent = has_proven_dependent_type(e);
    if (type_dependent) dependent_calls.push_back(op_at);
    if (op == not_) {
      const u8 flags = expr_flag::dependent | (e.info.flags & expr_flag::deferred_decay_copy);
      ExprInfo info{builtin(Builtin::dependent), ValueCategory::prvalue, flags};
      return node(ast::Unary{info, op, at(e, begin)}, begin, end, info);
    }
    // [temp.dep.expr]: for a genuinely type-dependent operand, even selecting the operator can
    // require replay. The result need not have the operand's type.
    const u8 flags = type_dependent ? expr_flag::type_dependent : 0;
    return dependent_node({e}, begin, end, std::nullopt, ValueCategory::prvalue, flags);
  }
  static constexpr std::string_view unary_spellings[] = {"+", "-", "!", "~", "*", "&", "++", "--", "", "", "", ""};
  if (std::string_view sp = unary_spellings[std::to_underlying(op)]; !sp.empty())
    if (auto o = overloaded(sp, {e}, begin, end, op_at)) return *o;
  // [over.inc]/1: postfix `x++` calls `x.operator++(0)` or `operator++(x, 0)`, a dummy `int`
  // argument that keeps the postfix overloads apart from the prefix ones.
  if (op == post_inc || op == post_dec) {
    const QualType int_type = builtin(Builtin::int_);
    const Ex zero = literal(int_type, w_->values.integer(int_type, 0), ValueCategory::prvalue, end, end);
    if (auto o = overloaded(op == post_inc ? "++" : "--", {e, zero}, begin, end, op_at)) return *o;
  }
  // `+closure`: the built-in `+` of the pointer its conversion function gives ([over.built]/9).
  if (op == plus && types().is_class(e.type()))
    if (const ClassRec* r = class_rec(types().class_of(e.type())); r && r->closure)
      for (const MemberDeclRec& m : r->members)
        if (m.is_static && !m.is_template && (m.name == ins().names.intern("__invoke") ||
                                              m.name == ins().names.intern("operator()"))) {
          Ex p = invoker_pointer(e, {m.entity, m.type});
          return {p.id, begin, end, p.info};
        }
  auto make = [&](Ex operand, QualType t, ValueCategory cat) {
    ExprInfo info{t, cat, 0, cat == ValueCategory::prvalue ? u8(0) : operand.info.bit_width};
    return node(ast::Unary{info, op, at(operand, begin)}, begin, end, info);
  };
  switch (op) {
  case real_part:
  case imag_part: {
    if (types().is_complex(e.type())) {
      const QualType elem = types().add_cv(types().complex_elem(e.type()), Types::cv(types().canonical(e.type())));
      return make(e, e.glvalue() ? elem : Types::unqualified(elem), e.cat());
    }
    Ex o = rvalue(e);
    if (!o.ok()) return {NodeId::none, begin, end};
    if (types().is_arithmetic(o.type())) return make(o, o.type(), ValueCategory::prvalue);
    diag(op_at, Diag::invalid_operand, e.type());
    return {NodeId::none, begin, end};
  }
  case plus:
  case minus:
  case compl_: {
    Ex o = promote(e);
    QualType t = o.type();
    if ((op == plus || op == minus) && types().is_complex(t)) return make(o, t, ValueCategory::prvalue);
    bool ok = op == compl_ ? types().is_integral(t) : types().is_arithmetic(t) || (op == plus && types().is_pointer(t));
    if (!ok) {
      diag(op_at, Diag::invalid_operand, e.type());
      return {NodeId::none, begin, end};
    }
    return make(o, t, ValueCategory::prvalue);
  }
  case not_: {
    Ex o = to_bool(e, e.begin);
    if (!o.ok()) return {NodeId::none, begin, end};
    return make(o, builtin(Builtin::bool_), ValueCategory::prvalue);
  }
  case deref: {
    Ex o = rvalue(e);
    if (!types().is_pointer(o.type()) || types().is_void(types().pointee(o.type()))) {
      diag(op_at, Diag::indirection_not_pointer, e.type());
      return {NodeId::none, begin, end};
    }
    return make(o, types().pointee(o.type()), ValueCategory::lvalue);
  }
  case address_of:
    return builtin_address_of(e, begin, end, op_at);
  case pre_inc:
  case pre_dec:
  case post_inc:
  case post_dec: {
    // [expr.pre.incr], [expr.post.incr]: a modifiable lvalue of arithmetic type other than
    // bool, or a pointer to a complete object type.
    if (!check_modifiable(e, e.begin)) return {NodeId::none, begin, end};
    QualType t = e.type();
    if (types().is(t, Builtin::bool_)) {
      diag(op_at, Diag::increment_bool);
      return {NodeId::none, begin, end};
    }
    if (!types().is_arithmetic(t) && !is_object_pointer(t)) {
      diag(op_at, Diag::invalid_operand, t);
      return {NodeId::none, begin, end};
    }
    if (types().is_pointer(t) && (!require_supported_virtual_layout(types().pointee(t), op_at) ||
                                  !require_valid_object_layout(types().pointee(t), op_at)))
      return {NodeId::none, begin, end};
    bool pre = op == pre_inc || op == pre_dec;
    return make(e, pre ? t : Types::unqualified(t), pre ? ValueCategory::lvalue : ValueCategory::prvalue);
  }
  }
  std::unreachable();
}

auto Sema::member_pointer_access(Ex object, Ex pointer, bool arrow, u32 op_at) -> Ex {
  u32 begin = object.begin, end = pointer.end;
  Ex fail{NodeId::none, begin, end};
  pointer = rvalue(pointer);
  if (!pointer.ok()) return fail;
  TypeRec member = types().rec(pointer.type());
  if (member.kind != TypeKind::member_pointer) {
    diag(op_at, Diag::member_pointer_operand, arrow ? lex::Tk::arrowstar : lex::Tk::periodstar, pointer.type());
    return fail;
  }
  QualType owner = object.type();
  if (arrow) {
    object = rvalue(object);
    if (!object.ok()) return fail;
    if (!types().is_pointer(object.type()) || !types().is_class(types().pointee(object.type()))) {
      diag(op_at, Diag::member_pointer_arrow_object, object.type());
      return fail;
    }
    owner = types().pointee(object.type());
  } else if (!types().is_class(owner)) {
    diag(op_at, Diag::member_pointer_object, owner);
    return fail;
  }
  const bool wasm_pmf = w_->target.is_wasm() && types().is_function(member.inner);
  if (!same_unqualified(owner, member.member_owner)) {
    int paths = 0;
    if (base_path(types().class_of(owner), types().class_of(member.member_owner), paths)) {
      if (wasm_pmf) {
        if (!arrow && !object.glvalue()) object = materialize(object, owner, false);
        object = to_base(object, types().class_of(member.member_owner), op_at);
        if (!object.ok()) return fail;
        owner = arrow ? types().pointee(object.type()) : object.type();
      } else {
        diag(op_at, Diag::member_pointer_values);
        return fail;
      }
    } else {
      diag(op_at, Diag::member_pointer_wrong_class, member.member_owner, owner);
      return fail;
    }
  }
  if (types().is_function(member.inner)) {
    if (!wasm_pmf) {
      diag(op_at, Diag::member_pointer_values);
      return fail;
    }
    if (!arrow && !object.glvalue()) object = materialize(object, owner, false);
    ExprInfo info{member.inner, ValueCategory::prvalue, 0};
    const auto op = arrow ? ast::OrderedOp::arrow_star : ast::OrderedOp::dot_star;
    return node(ast::OrderedBinary{info, op, at(object, begin), at(pointer, begin)}, begin, end, info);
  }
  if (!arrow && !object.glvalue()) object = materialize(object, owner, false);
  ValueCategory cat = arrow || object.cat() == ValueCategory::lvalue ? ValueCategory::lvalue : ValueCategory::xvalue;
  ExprInfo info{types().add_cv(member.inner, object_cv(owner)), cat, 0};
  const auto op = arrow ? ast::OrderedOp::arrow_star : ast::OrderedOp::dot_star;
  return node(ast::OrderedBinary{info, op, at(object, begin), at(pointer, begin)}, begin, end, info);
}

auto Sema::binary(BinOp op, Ex l, Ex r, u32 op_at) -> Ex {
  using enum BinOp;
  u32 begin = l.begin, end = r.end;
  if (!l.ok() || !r.ok()) return {NodeId::none, begin, end};
  if (dependent(l) || dependent(r)) {
    if (has_proven_dependent_type(l) || has_proven_dependent_type(r)) {
      dependent_calls.push_back(op_at);
      return dependent_node({l, r}, begin, end, std::nullopt, ValueCategory::prvalue, expr_flag::type_dependent);
    }
    if (types().is_integral(l.type()) && types().is_integral(r.type())) {
      switch (op) {
      case add: case sub: case mul: case div: case rem:
      case bit_and: case bit_xor: case bit_or: {
        auto replay_operand = [&](Ex e) {
          if (!dependent(e) || (e.info.flags & expr_flag::dependent_integral_arithmetic)) return true;
          while (auto p = as<ast::Paren>(e)) e.id = p->operand.id;
          auto literal = as<ast::Literal>(e);
          return literal && ins().values.is<ast::VDepParam>(literal->value);
        };
        const u8 flags = replay_operand(l) && replay_operand(r) ? expr_flag::dependent_integral_arithmetic : u8{0};
        return dependent_node({l, r}, begin, end, integral_common_type(l, r), ValueCategory::prvalue, flags);
      }
      default: break;
      }
    }
    return dependent_node({l, r}, begin, end);
  }
  if (op == dot_star || op == arrow_star) return member_pointer_access(l, r, op == arrow_star, op_at);
  const bool equality_rewrite = op == eq || op == ne;
  const bool three_way_rewrite = op == spaceship || op == lt || op == gt || op == le || op == ge;
  if (three_way_rewrite && !rewriting_three_way_)
    if (auto result = ranked_three_way(op, l, r, begin, end, op_at)) return *result;
  if (auto o = overloaded(binary_spellings[std::to_underlying(op)], {l, r}, begin, end, op_at,
                          /*rank_failed_member=*/!equality_rewrite && !three_way_rewrite))
    return *o;
  if (equality_rewrite)
    if (auto o = rewritten_equality(op == ne, l, r, begin, end, op_at)) return *o;
  if (three_way_rewrite)
    if (auto o = rewritten_three_way(op, l, r, begin, end, op_at)) return *o;
  if (op == spaceship) return builtin_three_way(l, r, begin, end, op_at);
  if (auto converted = builtin_class_operands(op, l, r, op_at)) {
    if (!converted->first.ok() || !converted->second.ok()) return {NodeId::none, begin, end};
    l = converted->first;
    r = converted->second;
  }
  auto bin = [&](ast::BinaryOp k, Ex a, Ex c, QualType t) {
    ExprInfo info{t, ValueCategory::prvalue, rewriting_three_way_ ? ast::Binary::rewritten_three_way : u8{0}};
    return node(ast::Binary{info, k, at(a, begin), at(c, begin)}, begin, end, info);
  };
  auto ordered = [&](ast::OrderedOp k, Ex a, Ex c, ExprInfo info) {
    return node(ast::OrderedBinary{info, k, at(a, begin), at(c, begin)}, begin, end, info);
  };
  auto invalid = [&] {
    diag(op_at, Diag::invalid_operands, l.type(), r.type());
    return Ex{NodeId::none, begin, end};
  };
  switch (op) {
  case logical_and:
  case logical_or: {
    Ex a = to_bool(l, l.begin), c = to_bool(r, r.begin);
    if (!a.ok() || !c.ok()) return {NodeId::none, begin, end};
    return ordered(op == logical_and ? ast::OrderedOp::logical_and : ast::OrderedOp::logical_or, a, c,
                   {builtin(Builtin::bool_), ValueCategory::prvalue, 0});
  }
  case comma:
    // [expr.comma]: the left operand is discarded. Only the right produces the result.
    l = resolve_decltype_operand(l, l.begin);
    if (!l.ok()) return {NodeId::none, begin, end};
    r = resolve_decltype_operand(r, r.begin);
    if (!r.ok()) return {NodeId::none, begin, end};
    if (!l.glvalue() && (!require_concrete_call_result(l.type(), l.begin) || !check_destructor_access(l.type(), l.begin)))
      return {NodeId::none, begin, end};
    if (auto replacement = discard_enclosing_local(l)) l = *replacement;
    else l = discard_gcc_reinterpretation(l);
    return ordered(ast::OrderedOp::comma, l, r, r.info);
  case shl:
  case shr: {
    Ex a = promote(l), c = promote(r);
    if (!a.ok() || !c.ok()) return {NodeId::none, begin, end};
    if (!types().is_integral(a.type()) || !types().is_integral(c.type())) return invalid();
    return ordered(op == shl ? ast::OrderedOp::shl : ast::OrderedOp::shr, a, c, {a.type(), ValueCategory::prvalue, 0});
  }
  default: break;
  }
  if (op == eq || op == ne) {
    if (address_set(r) && !address_set(l)) {
      Ex a0 = rvalue(l);
      if (!a0.ok()) return {NodeId::none, begin, end};
      r = overload_address(r, a0.type(), r.begin);
      l = a0;
    } else if (address_set(l) && !address_set(r)) {
      Ex c0 = rvalue(r);
      if (!c0.ok()) return {NodeId::none, begin, end};
      l = overload_address(l, c0.type(), l.begin);
      r = c0;
    }
  }
  Ex a = rvalue(l), c = rvalue(r);
  if (!a.ok() || !c.ok()) return {NodeId::none, begin, end};
  // [expr.arith.conv]: unscoped enumerations are promoted; a scoped one is compared only with
  // its own type, by value; enumerations do not otherwise mix.
  if (types().is_enum(a.type()) || types().is_enum(c.type())) {
    bool cmp = op == lt || op == gt || op == le || op == ge || op == eq || op == ne;
    if (is_scoped_enum(a.type()) || is_scoped_enum(c.type())) {
      if (!cmp || types().canonical(Types::unqualified(a.type())) != types().canonical(Types::unqualified(c.type())))
        return invalid();
      QualType u = underlying_of(a.type());
      a = convert_node(a, ast::ConversionKind::integral, u);
      c = convert_node(c, ast::ConversionKind::integral, u);
    } else {
      if (types().is_enum(a.type()) && types().is_enum(c.type()) &&
          types().canonical(Types::unqualified(a.type())) != types().canonical(Types::unqualified(c.type())))
        return invalid();  // P2864: arithmetic between different enumerations is ill-formed
      if (types().is_floating(a.type()) || types().is_floating(c.type()))
        return invalid();  // [expr.arith.conv]/1: and between an enumeration and a floating type
      if (types().is_enum(a.type())) a = promote(a);
      if (types().is_enum(c.type())) c = promote(c);
    }
  }
  QualType ta = a.type(), tc = c.type();
  if (types().is_complex(ta) || types().is_complex(tc)) {
    if ((op == add || op == sub || op == mul || op == div || op == eq || op == ne) &&
        (types().is_complex(ta) || types().is_arithmetic(ta)) &&
        (types().is_complex(tc) || types().is_arithmetic(tc))) {
      QualType ea = types().is_complex(ta) ? types().complex_elem(ta) : ta;
      QualType ec = types().is_complex(tc) ? types().complex_elem(tc) : tc;
      auto common_elem = ast::usual_arithmetic(ins(), w_->target, Types::unqualified(types().canonical(ea)),
                                               Types::unqualified(types().canonical(ec)));
      if (common_elem) {
        QualType cty = types().complex(*common_elem);
        if (!same_unqualified(ta, cty)) a = convert(a, cty, a.begin);
        if (!same_unqualified(tc, cty)) c = convert(c, cty, c.begin);
        if (!a.ok() || !c.ok()) return {NodeId::none, begin, end};
        const ast::BinaryOp bk = op == add ? ast::BinaryOp::add
                                 : op == sub ? ast::BinaryOp::sub
                                 : op == mul ? ast::BinaryOp::mul
                                 : op == div ? ast::BinaryOp::div
                                 : op == eq  ? ast::BinaryOp::eq
                                             : ast::BinaryOp::ne;
        return bin(bk, a, c, (op == eq || op == ne) ? builtin(Builtin::bool_) : cty);
      }
    }
    return invalid();
  }
  bool arith = types().is_arithmetic(ta) && types().is_arithmetic(tc);
  bool integral = types().is_integral(ta) && types().is_integral(tc);
  auto arithmetic_bin = [&](ast::BinaryOp kind) {
    QualType t = arithmetic_conversions(a, c);
    return bin(kind, a, c, t);
  };
  static constexpr std::array<ast::BinaryOp, 19> kinds{
      ast::BinaryOp::mul, ast::BinaryOp::div, ast::BinaryOp::rem, ast::BinaryOp::add, ast::BinaryOp::sub,
      ast::BinaryOp::mul, ast::BinaryOp::mul, ast::BinaryOp::lt, ast::BinaryOp::gt, ast::BinaryOp::le,
      ast::BinaryOp::ge, ast::BinaryOp::eq, ast::BinaryOp::ne, ast::BinaryOp::bit_and, ast::BinaryOp::bit_xor,
      ast::BinaryOp::bit_or, ast::BinaryOp::mul, ast::BinaryOp::mul, ast::BinaryOp::mul};
  ast::BinaryOp k = kinds[std::to_underlying(op)];
  switch (op) {
  case mul:
  case div:
    if (!arith) return invalid();
    return arithmetic_bin(k);
  case rem:
  case bit_and:
  case bit_xor:
  case bit_or:
    if (!integral) return invalid();
    return arithmetic_bin(k);
  case add:
  case sub:
    if (arith) return arithmetic_bin(k);
    // [expr.add]: a pointer to a complete object type and an integer; or, for `-`, two
    // pointers to the same type, giving std::ptrdiff_t (long).
    if (is_object_pointer(ta) && types().is_integral(tc)) {
      if (!require_supported_virtual_layout(types().pointee(ta), op_at) ||
          !require_valid_object_layout(types().pointee(ta), op_at))
        return {NodeId::none, begin, end};
      return bin(k, a, promote(c), ta);
    }
    if (op == add && types().is_integral(ta) && is_object_pointer(tc)) {
      if (!require_supported_virtual_layout(types().pointee(tc), op_at) ||
          !require_valid_object_layout(types().pointee(tc), op_at))
        return {NodeId::none, begin, end};
      return bin(k, promote(a), c, tc);
    }
    if (op == sub && is_object_pointer(ta) && is_object_pointer(tc) &&
        Types::unqualified(types().pointee(ta)) == Types::unqualified(types().pointee(tc))) {
      if (!require_supported_virtual_layout(types().pointee(ta), op_at) ||
          !require_valid_object_layout(types().pointee(ta), op_at))
        return {NodeId::none, begin, end};
      return bin(k, a, c, builtin(Builtin::long_));
    }
    if (types().is_pointer(ta) && types().is_integral(tc)) {
      diag(op_at, Diag::pointer_arithmetic_void, ta);
      return {NodeId::none, begin, end};
    }
    return invalid();
  case lt:
  case gt:
  case le:
  case ge:
  case eq:
  case ne: {
    QualType b = builtin(Builtin::bool_);
    if (arith) {
      arithmetic_conversions(a, c);
      return bin(k, a, c, b);
    }
    // [expr.rel], [expr.eq]: pointers converted to their composite pointer type; for the
    // equality operators also a pointer and a null pointer constant.
    bool equality = op == eq || op == ne;
    if (equality && ((types().is_member_pointer(ta) &&
                      (same_unqualified(ta, tc) || types().is(tc, Builtin::nullptr_t) || is_null_pointer_constant(r))) ||
                     (types().is_member_pointer(tc) &&
                      (types().is(ta, Builtin::nullptr_t) || is_null_pointer_constant(l))))) {
      if (w_->target.is_wasm()) {
        if (types().is_member_pointer(ta) && !same_unqualified(ta, tc))
          c = null_member_pointer_conversion(c, ta);
        else if (types().is_member_pointer(tc) && !same_unqualified(ta, tc))
          a = null_member_pointer_conversion(a, tc);
        return bin(k, a, c, b);
      }
      diag(op_at, Diag::member_pointer_values);
      return {NodeId::none, begin, end};
    }
    switch (composite_pointers(a, c, /*function_pointers=*/true, op_at)) {
    case Composite::converted: return bin(k, a, c, b);
    case Composite::failed: return {NodeId::none, begin, end};
    case Composite::none: break;
    }
    if (equality && types().is(ta, Builtin::nullptr_t) && types().is(tc, Builtin::nullptr_t)) return bin(k, a, c, b);
    if (equality && types().is_pointer(ta) && (types().is(tc, Builtin::nullptr_t) || is_null_pointer_constant(r)))
      return bin(k, a, convert_node(c, ast::ConversionKind::null_pointer, ta), b);
    if (equality && types().is_pointer(tc) && (types().is(ta, Builtin::nullptr_t) || is_null_pointer_constant(l)))
      return bin(k, convert_node(a, ast::ConversionKind::null_pointer, tc), c, b);
    return invalid();
  }
  default: break;
  }
  std::unreachable();
}

auto Sema::composite_pointers(Ex& a, Ex& c, bool function_pointers, u32 op_at) -> Composite {
  QualType ta = a.type(), tc = c.type();
  if (auto to = composite_void_pointer(ta, tc)) {
    a = convert(a, *to, op_at);
    c = convert(c, *to, op_at);
    return a.ok() && c.ok() ? Composite::converted : Composite::failed;
  }
  if (auto to = composite_function_pointer(ta, tc)) {
    if (!function_pointers) return Composite::none;
    a = convert(a, *to, op_at);
    c = convert(c, *to, op_at);
    return Composite::converted;
  }
  if (!types().is_pointer(ta) || !types().is_pointer(tc)) return Composite::none;
  QualType pa = types().pointee(ta), pc = types().pointee(tc);
  if (!function_pointers && (types().is_function(pa) || types().is_function(pc))) return Composite::none;
  // [expr.type]/4.6: a pointer to a derived class converted to one to its base class.
  if (base_depth(pa, pc)) {
    a = to_base(a, types().class_of(pc), op_at);
    if (!a.ok()) return Composite::failed;
    ta = a.type();
    pa = types().pointee(ta);
  } else if (base_depth(pc, pa)) {
    c = to_base(c, types().class_of(pa), op_at);
    if (!c.ok()) return Composite::failed;
    tc = c.type();
    pc = types().pointee(tc);
  }
  QualType unqualified = Types::unqualified(pa);
  Cv ca = Types::cv(pa), cc = Types::cv(pc);
  if (unqualified != Types::unqualified(pc)) {
    // [expr.type], [conv.qual]: complete arrays of the same shape combine the
    // cv-qualifiers of their elements, including through nested array dimensions.
    if (!types().is_array(pa)) return Composite::none;
    unqualified = object_unqualified(pa);
    if (unqualified != object_unqualified(pc) || !is_complete(pa)) return Composite::none;
    ca = object_cv(pa);
    cc = object_cv(pc);
  }
  Cv cv = Cv(std::to_underlying(ca) | std::to_underlying(cc));
  QualType composite = types().pointer(types().add_cv(unqualified, cv));
  if (ta != composite) a = convert_node(a, ast::ConversionKind::qualification, composite);
  if (tc != composite) c = convert_node(c, ast::ConversionKind::qualification, composite);
  return Composite::converted;
}

auto Sema::comparison_category(Ordering k, std::optional<u32> at_) -> std::optional<ComparisonCategory> {
  static constexpr std::string_view names[] = {"partial_ordering", "weak_ordering", "strong_ordering"};
  const NameId name = ins().names.intern(names[std::to_underlying(k)]);
  auto missing = [&] -> std::optional<ComparisonCategory> {
    if (at_) diag(*at_, Diag::comparison_category_missing, name);
    return std::nullopt;
  };
  const auto std_scope = scope_member(global_scope(), ins().names.intern("std"), false);
  if (!std_scope || !std_scope->ns) return missing();
  const auto found = scope_member(*std_scope, name, false);
  if (!found || !found->type || !types().is_class(*found->type) || !is_complete(*found->type)) return missing();
  const QualType type = Types::unqualified(*found->type);
  const EntityId cls = types().class_of(type);
  std::vector<std::string_view> members{"less", k == Ordering::strong ? "equal" : "equivalent", "greater"};
  if (k == Ordering::partial) members.push_back("unordered");
  ComparisonCategory r{type, {}};
  for (std::string_view m : members) {
    const auto value = find_member(cls, ins().names.intern(m));
    if (!value || value->ambiguous || !value->member || value->member->is_function || !value->member->is_static ||
        Types::unqualified(types().canonical(value->member->type)) != types().canonical(type))
      return missing();
    if (at_ && !q_->use_static_member(value->member->entity)) return std::nullopt;
    r.values.push_back(value->member->entity);
  }
  return r;
}

auto Sema::builtin_three_way(Ex l, Ex r, u32 begin, u32 end, u32 op_at) -> Ex {
  const Ex fail{NodeId::none, begin, end};
  auto invalid = [&] {
    diag(op_at, Diag::invalid_operands, l.type(), r.type());
    return fail;
  };
  // /6 converts an array operand only when the other is an object pointer.
  if (types().is_array(types().referee(l.type())) && types().is_array(types().referee(r.type()))) return invalid();
  Ex a = rvalue(l), c = rvalue(r);
  if (!a.ok() || !c.ok()) return fail;
  // /3: a `bool` operand only with another.
  if (types().is(Types::unqualified(a.type()), Builtin::bool_) != types().is(Types::unqualified(c.type()), Builtin::bool_))
    return invalid();
  std::optional<Ordering> ordering;
  // The operands before the usual arithmetic conversions, for the narrowing check. A bit-field
  // keeps its width, which can make the conversion not narrowing ([dcl.init.list]/7.4).
  Ex from_a = a, from_c = c;
  from_a.info.bit_width = l.info.bit_width;
  from_c.info.bit_width = r.info.bit_width;
  if (types().is_enum(a.type()) || types().is_enum(c.type())) {
    if (types().canonical(Types::unqualified(a.type())) == types().canonical(Types::unqualified(c.type()))) {
      // /5: two of one enumeration, compared as its underlying type.
      const QualType u = underlying_of(a.type());
      a = convert_node(a, ast::ConversionKind::integral, u);
      c = convert_node(c, ast::ConversionKind::integral, u);
      ordering = Ordering::strong;
    } else {
      // /4: an unscoped enumeration with an integral type, as its promoted type.
      auto integral = [&](const Ex& e) { return types().is_integral(e.type()) || is_unscoped_enum(e.type()); };
      if (is_scoped_enum(a.type()) || is_scoped_enum(c.type()) ||
          (types().is_enum(a.type()) && types().is_enum(c.type())) || !integral(a) || !integral(c))
        return invalid();
      if (types().is_enum(a.type())) a = promote(a);
      if (types().is_enum(c.type())) c = promote(c);
    }
  }
  if (!ordering && types().is_arithmetic(a.type()) && types().is_arithmetic(c.type())) {
    // /4: the usual arithmetic conversions, where a narrowing conversion other than from an
    // integral type to a floating type is ill-formed.
    const QualType t = arithmetic_conversions(a, c);
    for (const Ex& from : {from_a, from_c}) {
      if (types().is_floating(t) && !types().is_floating(from.type())) continue;
      if (narrows(from, t)) {
        diag(from.begin, Diag::three_way_narrowing, from.type(), t);
        return fail;
      }
    }
    ordering = types().is_floating(t) ? Ordering::partial : Ordering::strong;
  }
  if (!ordering && types().is_pointer(a.type()) && types().is_pointer(c.type())) {
    // /6: object pointers converted to their composite pointer type.
    switch (composite_pointers(a, c, /*function_pointers=*/false, op_at)) {
    case Composite::converted: ordering = Ordering::strong; break;
    case Composite::failed: return fail;
    case Composite::none: break;
    }
  }
  if (!ordering) return invalid();  // /7
  const auto category = comparison_category(*ordering, op_at);
  if (!category) return fail;
  ExprInfo info{category->type, ValueCategory::prvalue, 0};
  const auto results = ins().intern_seq(std::span<const EntityId>(category->values));
  return node(ast::ThreeWay{info, at(a, begin), at(c, begin), results}, begin, end, info);
}

auto Sema::ranked_three_way(BinOp op, Ex l, Ex r, u32 begin, u32 end, u32 op_at) -> std::optional<Ex> {
  const std::array operand_types{types().referee(l.type()), types().referee(r.type())};
  if (!types().is_class(operand_types[0]) && !types().is_class(operand_types[1])) return std::nullopt;
  const std::array operands{l, r};
  const NameId conversion = ins().names.intern(lex::conversion_function_name);
  std::array<EntityId, 2> owners{EntityId::none, EntityId::none};
  for (std::size_t i = 0; i < operands.size(); ++i) {
    const Ex& operand = operands[i];
    const QualType type = operand_types[i];
    if (operand.info.bit_width || Types::is_volatile(types().canonical(type))) return std::nullopt;
    if (types().is_integral(type)) continue;
    if (!types().is_class(type)) return std::nullopt;
    const EntityId owner = types().class_of(type);
    const auto& entity = w_->entities.rec(owner);
    if (entity.kind != EntityKind::class_ || entity.templ != EntityId::none) return std::nullopt;
    const ClassRec* record = class_rec(owner);
    if (!record || !record->member_declarations_valid || !record->bases.empty() ||
        std::ranges::contains(record->members, conversion, &MemberDeclRec::name) || !is_complete(type))
      return std::nullopt;
    owners[i] = owner;
  }

  const bool instantiated = q_->dependent_call(op_at);  // [temp.dep.candidate]
  // The complete ordinary relational candidate set is a separate ranking case.
  // Check declarations, including those for which a call would fail.
  if (op != BinOp::spaceship) {
    const NameId ordinary = ins().names.intern(std::string("operator") +
                                              std::string(binary_spellings[std::to_underlying(op)]));
    if (owners[0] != EntityId::none && find_member(owners[0], ordinary)) return std::nullopt;
    auto nonmembers = ordinary_operator_nonmembers(ordinary);
    add_operator_adl(nonmembers, ordinary, operands, /*at_instantiation=*/false);
    if (instantiated) add_operator_adl(nonmembers, ordinary, operands, /*at_instantiation=*/true);
    if (!nonmembers.empty()) return std::nullopt;
  }

  auto argument_rank = [&](const Ex& operand, QualType parameter) -> std::optional<Ics> {
    const QualType source = types().referee(operand.type());
    const QualType target = types().referee(parameter);
    if (Types::is_volatile(types().canonical(target))) return std::nullopt;
    if (same_unqualified(source, target)) return ics(operand, parameter);
    if (types().is_class(target)) {
      const ClassRec* record = class_rec(types().class_of(target));
      if (!record || !record->member_declarations_valid || !is_complete(target) || has_user_ctors(target))
        return std::nullopt;
      return Ics{};
    }
    // The source class has no bases or conversion functions.
    if (types().is_class(source)) return Ics{};
    if (!types().is_integral(target) || types().is_reference(parameter)) return std::nullopt;
    return ics(operand, parameter);
  };
  struct Ranked {
    std::array<Ics, 2> conversions{};
    const ast::DeclSema* nonmember = nullptr;
    const MemberDeclRec* member = nullptr;
    bool reversed = false;
  };
  const NameId name = ins().names.intern("operator<=>");
  auto nonmembers = ordinary_operator_nonmembers(name);
  add_operator_adl(nonmembers, name, operands, /*at_instantiation=*/false);
  if (instantiated) add_operator_adl(nonmembers, name, operands, /*at_instantiation=*/true);
  std::vector<Ranked> viable;
  for (std::size_t first = 0; first < operands.size(); ++first) {
    const std::size_t second = 1 - first;
    const bool reversed = first != 0;
    for (const ast::DeclSema& nonmember : nonmembers) {
      const auto function = types().rec(nonmember.type);
      if ((nonmember.flags & decl_flag::template_) || function.variadic || function.params.size() != 2)
        return std::nullopt;
      const auto first_rank = argument_rank(operands[first], function.params[0]);
      if (first_rank && !first_rank->viable) continue;
      const auto second_rank = argument_rank(operands[second], function.params[1]);
      if (second_rank && !second_rank->viable) continue;
      if (!first_rank || !second_rank) return std::nullopt;
      Ranked candidate{.nonmember = &nonmember, .reversed = reversed};
      candidate.conversions[first] = *first_rank;
      candidate.conversions[second] = *second_rank;
      viable.push_back(candidate);
    }
    if (owners[first] == EntityId::none) continue;
    for (const auto* member : member_functions(owners[first], name)) {
      const auto function = types().rec(member->type);
      if (member->is_static || member->is_template || function.variadic || function.params.size() != 1 ||
          (function.fn_cv != Cv::none && function.fn_cv != Cv::const_))
        return std::nullopt;
      const Ex& receiver = operands[first];
      const auto object = implicit_object_rank(function, object_cv(receiver.type()),
                                               receiver.cat() != ValueCategory::lvalue);
      if (!object.viable) continue;
      const auto argument = argument_rank(operands[second], function.params[0]);
      if (!argument) return std::nullopt;
      if (!argument->viable) continue;
      Ranked candidate{.member = member, .reversed = reversed};
      candidate.conversions[first] = object;
      candidate.conversions[second] = *argument;
      viable.push_back(candidate);
    }
  }
  if (viable.empty() || viable.front().reversed || !viable.back().reversed) return std::nullopt;
  const auto better = [&](const Ranked& a, const Ranked& b) {
    if (auto rank = better_conversions(a.conversions, b.conversions)) return *rank;
    // For <=> the forward candidate is non-rewritten. For a relational operator
    // both are rewritten and the forward candidate is not synthesized.
    return !a.reversed && b.reversed;
  };
  const auto selected = std::ranges::find_if(viable, [&](const Ranked& candidate) {
    return std::ranges::all_of(viable, [&](const Ranked& other) {
      return &candidate == &other || better(candidate, other);
    });
  });
  if (selected == viable.end()) {
    diag(op_at, Diag::ambiguous_call, name);
    return Ex{NodeId::none, begin, end};
  }

  const Ex first = selected->reversed ? r : l;
  const Ex second = selected->reversed ? l : r;
  Ex compared{NodeId::none, begin, end};
  if (selected->member) {
    Ex callee = member(first, false, name, first.end, op_at, op_at);
    if (!callee.ok()) return Ex{NodeId::none, begin, end};
    bound_.at(std::to_underlying(callee.id)).cands.assign(1, selected->member);
    compared = call(callee, {second}, end, op_at);
  } else {
    ExprInfo info{builtin(Builtin::overload_set), ValueCategory::lvalue, 0};
    Ex callee = node(ast::DeclRef{info, selected->nonmember->entity}, begin, begin, info);
    overloads_[std::to_underlying(callee.id)] = {*selected->nonmember};
    compared = call(callee, {first, second}, end, op_at);
  }
  if (!compared.ok()) return Ex{NodeId::none, begin, end};
  if (op == BinOp::spaceship && !selected->reversed) return Ex{compared.id, begin, end, compared.info};
  return apply_three_way_rewrite(op, compared, selected->reversed, begin, end, op_at);
}

auto Sema::assign(AsgOp op, Ex l, Ex r, u32 op_at) -> Ex {
  u32 begin = l.begin, end = r.end;
  if (!l.ok() || !r.ok()) return {NodeId::none, begin, end};
  if (dependent(l) || dependent(r)) {
    if (op == AsgOp::assign || (!has_proven_dependent_type(l) && !has_proven_dependent_type(r)))
      return dependent_node({l, r}, begin, end, std::nullopt, ValueCategory::lvalue);
    dependent_calls.push_back(op_at);
    return dependent_node({l, r}, begin, end, std::nullopt, ValueCategory::lvalue, expr_flag::type_dependent);
  }
  if (op == AsgOp::assign && types().is_class(l.type())) {
    NameId name = ins().names.intern("operator=");
    Ex callee = member(l, false, name, l.end, op_at, op_at);
    return callee.ok() ? member_call(callee, {r}, end, op_at, true) : Ex{NodeId::none, begin, end};
  }
  // `=` is a member only ([over.assign]); `operator_function_ok` rejects non-member ones.
  static constexpr std::string_view assign_spellings[] = {"=", "*=", "/=", "%=", "+=", "-=", "<<=", ">>=", "&=", "^=", "|="};
  if (auto o = overloaded(assign_spellings[std::to_underlying(op)], {l, r}, begin, end, op_at)) return *o;
  if (!check_modifiable(l, op_at)) return {NodeId::none, begin, end};
  QualType lt = l.type();
  QualType computation = Types::unqualified(lt);
  Ex c = r;
  if (op == AsgOp::assign) {
    c = convert(r, lt, r.begin);
  } else {
    Ex lv = rvalue(l);  // only to read its type; the IR loads the left operand itself
    QualType tl = lv.type();
    // [expr.arith.conv]/1: an enumeration and a floating type do not mix.
    if ((types().is_enum(tl) && types().is_floating(r.type())) || (types().is_floating(tl) && types().is_enum(r.type()))) {
      diag(op_at, Diag::invalid_operands, lt, r.type());
      return {NodeId::none, begin, end};
    }
    Ex rv = is_unscoped_enum(r.type()) ? promote(r) : rvalue(r);  // [conv.prom]
    if (!rv.ok()) return {NodeId::none, begin, end};
    QualType tr = rv.type();
    bool shift = op == AsgOp::shl || op == AsgOp::shr;
    bool integral_only = shift || op == AsgOp::rem || op == AsgOp::bit_and || op == AsgOp::bit_xor || op == AsgOp::bit_or;
    if (types().is_arithmetic(tl) && types().is_arithmetic(tr) &&
        (!integral_only || (types().is_integral(tl) && types().is_integral(tr)))) {
      if (shift) {
        computation = builtin(sema::promoted(w_->target, *types().builtin_of(tl), lv.info.bit_width));
        c = promote(rv);
      } else {
        Builtin left = sema::promoted(w_->target, *types().builtin_of(tl), lv.info.bit_width);
        Builtin right = sema::promoted(w_->target, *types().builtin_of(tr), rv.info.bit_width);
        Builtin common = common_integer(w_->target, left, right);
        computation = builtin(common);
        // [expr.assign]: `E1 op= E2` is `E1 = E1 op E2`, so the result converts back to E1's
        // type, and [conv.double] has no implicit conversion that lowers the rank there.
        if (const Builtin destination = *types().builtin_of(tl);
            ast::is_floating(common) && ast::is_floating(destination) &&
            !ast::implicit_float_conversion(w_->target, common, destination)) {
          diag(op_at, Diag::no_conversion, computation, lt);
          return {NodeId::none, begin, end};
        }
        c = convert(rv, computation, r.begin);
      }
    } else if ((op == AsgOp::add || op == AsgOp::sub) && is_object_pointer(tl) && types().is_integral(tr)) {
      if (!require_supported_virtual_layout(types().pointee(tl), op_at) ||
          !require_valid_object_layout(types().pointee(tl), op_at))
        return {NodeId::none, begin, end};
      computation = tl;
      c = promote(rv);
    } else {
      diag(op_at, Diag::invalid_operands, lt, r.type());
      return {NodeId::none, begin, end};
    }
  }
  if (!c.ok()) return {NodeId::none, begin, end};
  ExprInfo info{lt, ValueCategory::lvalue, 0, l.info.bit_width};
  return node(ast::Assign{info, ast::AssignOp(std::to_underlying(op)), at(l, begin), at(c, begin), computation}, begin,
              end, info);
}

auto Sema::assign_list(Ex l, const Braced& b, u32 op_at) -> Ex {
  u32 begin = l.begin, end = b.end;
  if (l.ok() && (dependent(l) || dependent(b))) return dependent_node({l}, begin, end, std::nullopt, ValueCategory::lvalue);
  if (!l.ok() || !check_modifiable(l, op_at)) return {NodeId::none, begin, end};
  const bool class_copy = types().is_class(l.type());
  if (class_copy) {
    if (!require_complete(l.type(), op_at) || !require_supported_virtual_layout(l.type(), op_at))
      return {NodeId::none, begin, end};
    const auto* cls = class_rec(types().class_of(l.type()));
    const auto* copy = cls ? cls->implicit_copy_assignment() : nullptr;
    // With only defaulted copy and move candidates, an empty list initializes a temporary
    // of the class type for the selected assignment operator ([expr.assign], [over.ics.list]).
    const NameId assignment = ins().names.intern("operator=");
    const bool empty_list_with_explicit_default = cls && b.clauses.empty() &&
      !std::ranges::contains(cls->introduced, assignment, &MemberDeclRec::name) &&
      std::ranges::any_of(cls->members, &MemberDeclRec::explicit_defaulted_assignment);
    const bool implicit_memberwise_or_overloaded = copy &&
      (copy->copy_assignment == CopyAssignment::memberwise ||
       std::ranges::count(cls->members, assignment, &MemberDeclRec::name) > 1);
    if ((empty_list_with_explicit_default || implicit_memberwise_or_overloaded) &&
        std::ranges::all_of(cls->members, [&](const MemberDeclRec& m) {
          return m.name != assignment ||
                 (m.copy_assignment != CopyAssignment::none &&
                  (empty_list_with_explicit_default || !m.explicit_defaulted_assignment));
        })) {
      Ex temporary = list_init(Types::unqualified(l.type()), b, Construction::copy_list);
      if (!temporary.ok()) return {NodeId::none, begin, end};
      return assign(AsgOp::assign, l, temporary, op_at);
    }
    CopyAssignment state = CopyAssignment::unsupported;
    if (copy && std::ranges::count(cls->members, copy->name, &MemberDeclRec::name) == 1)
      state = copy->copy_assignment == CopyAssignment::memberwise ? CopyAssignment::unsupported
                                                                  : copy->copy_assignment;
    if (!usable_copy_assignment(state, Types::unqualified(l.type()), op_at)) return {NodeId::none, begin, end};
    const auto* source = class_reference_list_operand(l.type(), b);
    if ((!source || !source->glvalue()) && !check_destructor_access(l.type(), b.begin))
      return {NodeId::none, begin, end};
  }
  Ex c = list_init(Types::unqualified(l.type()), b, Construction::copy_list);
  // The temporary the list initializes is destroyed at the end of the full-expression
  // ([class.temporary]/4): one with a destructor to run is materialized here.
  if (class_copy && c.ok() && !c.glvalue() && destructor_of(Types::unqualified(l.type())) != EntityId::none)
    c = materialize(c, Types::unqualified(l.type()), false);
  if (!c.ok()) return {NodeId::none, begin, end};
  ExprInfo info{l.type(), ValueCategory::lvalue, 0, l.info.bit_width};
  auto op = class_copy ? ast::AssignOp::trivial_class_copy : ast::AssignOp::assign;
  return node(ast::Assign{info, op, at(l, begin), at(c, begin), Types::unqualified(l.type())},
              begin, end, info);
}

auto Sema::supports_class_throw(EntityId cls, Ex value) -> bool {
  if (!w_->target.supports(ast::NativeOperation::hosted_trivial_class_throw) ||
      value.cat() != ValueCategory::prvalue || !ordinary_default_member_owner(cls)) return false;
  const auto& entity = w_->entities.rec(cls);
  if (entity.linkage != ast::Linkage::external) return false;
  for (EntityId scope = entity.scope; scope != EntityId::none; scope = w_->entities.rec(scope).scope)
    if (ins().names.spelling(w_->entities.rec(scope).name) == "(anonymous)") return false;

  // The original braces must explicitly initialize the field. Normalized lists can also
  // contain synthesized initializers for omitted fields.
  while (auto paren = as<ast::Paren>(value)) {
    value.begin += paren->operand.at;
    value.id = paren->operand.id;
  }
  const auto init = explicit_aggregate_prvalues_.find(value.begin);
  if (init == explicit_aggregate_prvalues_.end() || init->second.id != value.id ||
      list_elements(init->second).size() != 1) return false;

  const auto* record = class_rec(cls);
  if (!record || !record->member_declarations_valid || record->union_ || record->closure ||
      record->layout_requires_virtual_support || record->has_explicit_alignment() || record->unapplied_layout ||
      !record->bases.empty() || record->fields.size() != 1 || record->user_ctors ||
      record->destructor_declaration() != EntityId::none || !record->destructor_usable) return false;
  // [except.throw]: construction from const T& in an unrelated context must also work.
  // With only the ordinary int field, the eligible implicit copy takes const T& and is public.
  const auto& copy = record->trivial_copyability;
  if (copy.copy_constructor != CopyOperation::eligible_trivial ||
      copy.destructor != CopyOperation::eligible_trivial) return false;
  const auto& field = record->fields.front();
  if (types().canonical(field.type) != builtin(Builtin::int_) ||
      record->access_of(field.entity) != ast::Access::public_ || field.dmi ||
      field.bit_width || field.no_unique_address) return false;
  const auto* implicit = record->implicit_copy_assignment();
  return std::ranges::none_of(record->members, [&](const MemberDeclRec& m) {
    return &m != implicit && ins().names.spelling(m.name) == "operator=";
  });
}

auto Sema::class_exception_object(Ex value) -> Ex {
  const u32 at_ = value.begin;
  const Ex fail{NodeId::none, value.begin, value.end};
  const QualType object = Types::unqualified(types().canonical(value.type()));
  if (!require_concrete_object(object, at_)) return fail;
  // [expr.prim.id.unqual]/4: a local is moved unless the block scope of a try-block in the same
  // body intervenes between its declaration and the throw. GCC does not move a parenthesized name
  // (docs/compatibility.toml, throw-parenthesized-move).
  const bool parenthesized = as<ast::Paren>(value).has_value();
  if (const auto local = implicitly_movable_local(value);
      local && !(parenthesized && compatibility() == ast::Compatibility::gcc)) {
    const auto inner = std::ranges::find_if(try_bodies_ | std::views::reverse, [&](const TryBody& t) {
      return t.function == current_function && t.lambda_depth == lambdas_.size();
    });
    if (inner == try_bodies_.rend() || *local >= inner->first_local) value = implicitly_moved(value);
  }
  Ex init = convert(value, object, at_);
  if (!init.ok() || !check_destructor_access(object, at_)) return fail;
  if (compatibility() != ast::Compatibility::spec) return init;
  // [except.throw]/5: copy-initialization from a `const T` lvalue, in a context unrelated to T, is
  // well-formed, and the constructor it selects is odr-used even when the copy is elided.
  const Ex source = opaque_operand(types().add_cv(object, Cv::const_), ValueCategory::lvalue, at_);
  const Ex copy = convert(source, object, at_);
  if (!copy.ok()) return fail;
  if (const auto call = as<ast::CtorCall>(copy)) {
    const EntityId cls = types().class_of(object);
    const ast::Access access = class_rec(cls)->access_of(call->ctor);
    if (access != ast::Access::public_) {
      diag(at_, access == ast::Access::protected_ ? Diag::protected_member : Diag::private_member,
           w_->entities.rec(call->ctor).name, types().class_type(cls));
      return fail;
    }
  }
  return init;
}

auto Sema::throw_expression(std::optional<Ex> operand, u32 begin, u32 end) -> Ex {
  Ex fail{NodeId::none, begin, end};
  if (!check_exception_construct(begin, lex::Tk::kw_throw)) return fail;
  ExprInfo info{builtin(Builtin::void_), ValueCategory::prvalue, 0};
  if (!operand) return node(ast::Throw{info, {}}, begin, end, info);
  Ex value = *operand;
  if (!value.ok()) return fail;
  EntityId exception_class = EntityId::none, destructor = EntityId::none;
  bool staged = false;
  if (dependent(value)) {
    info.flags |= expr_flag::dependent;
  } else if (types().is_class(value.type())) {
    if (!require_complete(value.type(), value.begin)) return fail;
    exception_class = types().class_of(value.type());
    staged = supports_class_throw(exception_class, value);
    if (!staged) {
      value = class_exception_object(value);
      if (!value.ok()) return fail;
      destructor = destructor_of(value.type());
    }
  } else {
    if (compatibility() == ast::Compatibility::gcc && types().is_array(value.type()) &&
        !require_complete(value.type(), value.begin))
      return fail;
    value = rvalue(value);
    if (!value.ok() || !require_complete(value.type(), value.begin)) return fail;
    if (types().is_pointer(value.type())) {
      QualType pointee = types().pointee(value.type());
      if (!types().is_void(pointee) && !require_complete(pointee, value.begin)) return fail;
    }
  }
  return node(ast::Throw{info, at(value, begin), exception_class, destructor, staged ? 1u : 0u}, begin, end, info);
}

auto Sema::structural_conditional(Ex cond, Ex t, Ex f, u32 q_at) -> Ex {
  const u32 begin = cond.begin, end = f.end;
  const bool is_dependent = dependent(cond) || dependent(t) || dependent(f);
  const QualType left = types().canonical(t.type()), right = types().canonical(f.type());
  const QualType a = Types::unqualified(left), b = Types::unqualified(right);
  const Cv left_cv = Types::cv(left), right_cv = Types::cv(right);
  const bool left_to_right = cv_within(left_cv, right_cv);
  const bool glvalue = t.glvalue() && t.cat() == f.cat() && a == b &&
                       (left_to_right || cv_within(right_cv, left_cv));
  if (glvalue && (t.info.bit_width || f.info.bit_width)) {
    diag(q_at, Diag::bit_field_conditional);
    return {NodeId::none, begin, end};
  }
  QualType result = a == b ? a : integral_common_type(t, f);
  if (glvalue) result = left_to_right ? right : left;
  ExprInfo info{result, glvalue ? t.cat() : ValueCategory::prvalue, expr_flag::structural_projection};
  if (is_dependent) {
    const auto c = conditional_guard_operand(cond);
    const auto x = structural_conditional_operand(t), y = structural_conditional_operand(f);
    if (!c || !x || !y) {
      diag(q_at, Diag::not_supported, lex::Tk::question);
      return {NodeId::none, begin, end};
    }
    const std::array operands{*c, *x, *y};
    const auto value = ins().intern_value(ast::VDepConditional{result, b_->seq(std::span<const TemplateArg>(operands))});
    info.flags |= expr_flag::dependent;
    return node(ast::Literal{info, value}, begin, end, info);
  }

  // Form the ordinary conversions without folding an unchosen static constant reference.
  auto load = [&](Ex e) {
    return e.glvalue() ? convert_node(e, ast::ConversionKind::lvalue_to_rvalue, object_unqualified(e.type())) : e;
  };
  Ex c = load(cond);
  if (!types().is(c.type(), Builtin::bool_)) c = arithmetic_conversion(c, builtin(Builtin::bool_));
  if (glvalue) {
    if (left != result) t = convert_node(t, ast::ConversionKind::qualification, result, t.cat());
    if (right != result) f = convert_node(f, ast::ConversionKind::qualification, result, f.cat());
  } else {
    t = load(t);
    f = load(f);
    if (a != b) arithmetic_conversions(t, f);
  }
  return node(ast::Conditional{info, at(c, begin), at(t, begin), at(f, begin)}, begin, end, info);
}

auto Sema::conditional(Ex cond, Ex t, Ex f, u32 q_at, bool retain_class_parameter, bool retain_dependent_value) -> Ex {
  constexpr u8 unchecked_copy = ast::Conditional::unchecked_class_copy;
  u32 begin = cond.begin, end = f.end;
  if (!cond.ok() || !t.ok() || !f.ok()) return {NodeId::none, begin, end};
  auto throws = [&](Ex arm) {
    for (;;) {
      if (auto p = as<ast::Paren>(arm)) {
        arm = Ex{p->operand.id};
      } else if (auto c = as<ast::ImplicitConversion>(arm); c && c->conversion == ast::ConversionKind::to_void &&
                 compatibility() == ast::Compatibility::gcc) {
        arm = Ex{c->operand.id};
      } else {
        break;
      }
    }
    return as<ast::Throw>(arm).has_value();
  };
  const bool throws_then = throws(t);
  const bool throws_else = throws(f);
  if (!throws_then) t = resolve_decltype_operand(t, q_at);
  if (!throws_else) f = resolve_decltype_operand(f, q_at);
  if (!t.ok() || !f.ok()) return {NodeId::none, begin, end};
  // [expr.cond]/2: a throw arm leaves the other arm's type and value category intact.
  if (throws_then || throws_else) {
    Ex c = to_bool(cond, cond.begin);
    if (!c.ok()) return {NodeId::none, begin, end};
    ExprInfo info = throws_then ? f.info : t.info;
    info.flags &= ~unchecked_copy;
    if (dependent(c) || dependent(t) || dependent(f)) info.flags |= expr_flag::dependent;
    return node(ast::Conditional{info, at(c, begin), at(t, begin), at(f, begin)}, begin, end, info);
  }
  if (retain_class_parameter &&
      ((cond.info.flags | t.info.flags | f.info.flags) & expr_flag::structural_projection) &&
      types().is_integral(cond.type()) && types().is_integral(t.type()) && types().is_integral(f.type()))
    return structural_conditional(cond, t, f, q_at);
  if (retain_dependent_value && dependent(cond) && !dependent(t) && !dependent(f) && conditional_guard_operand(cond) &&
      structural_conditional_operand(t) && structural_conditional_operand(f)) {
    const QualType a = types().canonical(Types::unqualified(t.type()));
    const QualType b = types().canonical(Types::unqualified(f.type()));
    if ((types().is_integral(a) && types().is_integral(b)) || (types().is_enum(a) && a == b))
      return structural_conditional(cond, t, f, q_at);
  }

  if (dependent(cond) || dependent(t) || dependent(f)) {
    if (has_proven_dependent_type(cond) || has_proven_dependent_type(t) || has_proven_dependent_type(f))
      return dependent_node({cond, t, f}, begin, end, std::nullopt, ValueCategory::prvalue, expr_flag::type_dependent);
    // Concrete prvalue arms can determine the result type even when the value is dependent.
    if (!types().is_dependent(cond.type()) &&
        t.cat() == ValueCategory::prvalue && f.cat() == ValueCategory::prvalue) {
      if (!types().is_dependent(t.type()) && types().canonical(t.type()) == types().canonical(f.type()))
        return dependent_node({cond, t, f}, begin, end, t.type());
      if (types().is_integral(t.type()) && types().is_integral(f.type()))
        return dependent_node({cond, t, f}, begin, end, integral_common_type(t, f));
    }
    return dependent_node({cond, t, f}, begin, end);
  }
  Ex c = to_bool(cond, cond.begin);
  if (!c.ok()) return {NodeId::none, begin, end};
  ExprInfo info;
  // [expr.cond]/4.1: glvalues of one category, of a class and its base class: the derived one
  // converted to the base, as reference binding does.
  if (t.glvalue() && t.cat() == f.cat() && types().is_class(t.type()) && types().is_class(f.type())) {
    if (base_depth(t.type(), f.type()) && cv_within(object_cv(t.type()), object_cv(f.type())))
      t = to_base(t, types().class_of(f.type()), q_at);
    else if (base_depth(f.type(), t.type()) && cv_within(object_cv(f.type()), object_cv(t.type())))
      f = to_base(f, types().class_of(t.type()), q_at);
    if (!t.ok() || !f.ok()) return {NodeId::none, begin, end};
    // [expr.cond]/4.1, /5: glvalues of one class differing in cv-qualification: the less
    // qualified binds to a reference to the more qualified, and the result is that glvalue, so
    // `c ? const_pos : pos` copies nothing until a prvalue is needed.
    if (t.type() != f.type() && same_unqualified(t.type(), f.type())) {
      if (cv_within(object_cv(f.type()), object_cv(t.type())))
        f = convert_node(f, ast::ConversionKind::qualification, t.type(), f.cat());
      else if (cv_within(object_cv(t.type()), object_cv(f.type())))
        t = convert_node(t, ast::ConversionKind::qualification, f.type(), t.cat());
    }
  }
  if (t.glvalue() && t.cat() == f.cat() && t.type() == f.type()) {
    if (t.info.bit_width || f.info.bit_width) {
      diag(q_at, Diag::bit_field_conditional);
      return {NodeId::none, begin, end};
    }
    info = t.info;
    info.flags &= ~unchecked_copy;
  } else if (t.glvalue() != f.glvalue() &&
             (t.cat() == ValueCategory::lvalue || f.cat() == ValueCategory::lvalue) &&
             types().is_class(t.type()) && same_unqualified(t.type(), f.type()) &&
             cv_within(object_cv(t.type()), Cv::const_) && cv_within(object_cv(f.type()), Cv::const_)) {
    // [expr.cond]/4.3.1: convert the lvalue to the other arm's class prvalue by copy
    // initialization. The result is a prvalue of the more cv-qualified arm's type: `c ? cref :
    // T()` is a `const T`. The conditional's operand is an ordinary lvalue.
    Ex& source = t.glvalue() ? t : f;
    const QualType type = object_unqualified(t.type());
    const Cv cv = object_cv(t.type()) == Cv::const_ || object_cv(f.type()) == Cv::const_ ? Cv::const_ : Cv::none;
    source = construct(type, {source}, source.begin, source.end, Construction::copy);
    if (!source.ok()) return {NodeId::none, begin, end};
    info = {types().add_cv(type, cv), ValueCategory::prvalue, 0};
  } else {
    const bool unchecked_class_copy = (t.glvalue() && types().is_class(t.type())) ||
                                      (f.glvalue() && types().is_class(f.type()));
    Ex a = rvalue(t), b = rvalue(f);
    QualType ta = a.type(), tb = b.type();
    if (ta == tb) {
      // [expr.cond]/7.1: the same type, no further conversion.
      info = {ta, ValueCategory::prvalue, unchecked_class_copy ? unchecked_copy : u8{0}};
    } else if (types().is_void(ta) && types().is_void(tb)) {
      info = {ta, ValueCategory::prvalue, 0};
    } else if ((is_unscoped_enum(ta) && (types().is_integral(tb) || types().is_enum(tb))) ||
               (is_unscoped_enum(tb) && types().is_integral(ta))) {
      // [expr.cond]/7.2: arithmetic or enumeration operands take the usual arithmetic
      // conversions, where an unscoped enumeration is promoted ([expr.arith.conv]/1.3). Two
      // different enumerations do not mix (/1.2, P2864); neither do one and a floating type.
      if (types().is_enum(ta) && types().is_enum(tb)) {
        diag(q_at, Diag::incompatible_operands, t.type(), f.type());
        return {NodeId::none, begin, end};
      }
      if (types().is_enum(ta)) a = promote(a);
      if (types().is_enum(tb)) b = promote(b);
      if (!a.ok() || !b.ok()) return {NodeId::none, begin, end};
      info = {arithmetic_conversions(a, b), ValueCategory::prvalue, 0};
    } else if (types().is_arithmetic(ta) && types().is_arithmetic(tb)) {
      info = {arithmetic_conversions(a, b), ValueCategory::prvalue, 0};
    } else if (types().is_pointer(ta) && (tb == ta || is_null_pointer_constant(f))) {
      if (tb != ta) b = convert_node(b, ast::ConversionKind::null_pointer, ta);
      info = {ta, ValueCategory::prvalue, 0};
    } else if (types().is_pointer(tb) && is_null_pointer_constant(t)) {
      a = convert_node(a, ast::ConversionKind::null_pointer, tb);
      info = {tb, ValueCategory::prvalue, 0};
    } else if (auto to = composite_void_pointer(ta, tb)) {
      a = convert(a, *to, q_at);
      b = convert(b, *to, q_at);
      if (!a.ok() || !b.ok()) return {NodeId::none, begin, end};
      info = {*to, ValueCategory::prvalue, 0};
    } else if (auto to = composite_function_pointer(ta, tb)) {
      a = convert(a, *to, q_at);
      b = convert(b, *to, q_at);
      if (!a.ok() || !b.ok()) return {NodeId::none, begin, end};
      info = {*to, ValueCategory::prvalue, 0};
    } else if (types().is_pointer(ta) && types().is_pointer(tb) &&
               (base_depth(types().pointee(ta), types().pointee(tb)) || base_depth(types().pointee(tb), types().pointee(ta)))) {
      // [expr.cond]/7.3: the composite pointer type, a pointer to the base class.
      bool down = base_depth(types().pointee(ta), types().pointee(tb));
      if (down) a = convert(a, tb, q_at);
      else b = convert(b, ta, q_at);
      if (!a.ok() || !b.ok()) return {NodeId::none, begin, end};
      info = {down ? tb : ta, ValueCategory::prvalue, 0};
    } else if (types().is_pointer(ta) && types().is_pointer(tb) &&
               (qualification_convertible(ta, tb) || qualification_convertible(tb, ta))) {
      QualType to = qualification_convertible(ta, tb) ? tb : ta;
      if (ta != to) a = convert_node(a, ast::ConversionKind::qualification, to);
      if (tb != to) b = convert_node(b, ast::ConversionKind::qualification, to);
      info = {to, ValueCategory::prvalue, 0};
    } else {
      diag(q_at, Diag::incompatible_operands, t.type(), f.type());
      return {NodeId::none, begin, end};
    }
    t = a;
    f = b;
  }
  return node(ast::Conditional{info, at(c, begin), at(t, begin), at(f, begin)}, begin, end, info);
}

auto Sema::adl_associations(std::span<const Ex> args, bool at_instantiation, bool ordinary_call) -> AdlAssociations {
  AdlAssociations result;
  auto add_namespace = [&](EntityId entity) {
    EntityId ns = enclosing_namespace(entity);
    if (!std::ranges::contains(result.namespaces, ns)) result.namespaces.push_back(ns);
  };
  auto add_class = [&](EntityId cls) {
    // A class template specialization is associated too: its friends are found once it is
    // instantiated, which `adl_class` does where it can be ([temp.inst]/2, #259).
    const EntityRec& entity = w_->entities.rec(cls);
    if (entity.kind == EntityKind::class_template) return;
    if (!std::ranges::contains(result.classes, cls)) result.classes.push_back(cls);
  };
  // [basic.lookup.argdep]/3: bases contribute their entities. Expanding a base's template
  // arguments requires a separate occurrence of its type in the argument walk.
  std::vector<EntityId> base_walk;
  auto collect_bases = [&](this auto&& visit, EntityId cls) -> void {
    if (!ordinary_call && w_->entities.rec(cls).templ != EntityId::none) return;
    if (std::ranges::contains(base_walk, cls)) return;
    base_walk.push_back(cls);
    if (const ClassRec* c = q_->adl_class(cls, at_instantiation)) {
      for (const BaseRec& b : c->bases) {
        add_namespace(b.cls);
        add_class(b.cls);
        visit(b.cls);
      }
    }
  };
  std::vector<QualType> expanded_types;
  auto collect = [&](this auto&& visit, QualType t) -> void {
    t = Types::unqualified(types().canonical(t));
    if (std::ranges::contains(expanded_types, t)) return;
    expanded_types.push_back(t);
    TypeRec r = types().rec(t);
    switch (r.kind) {
    case TypeKind::class_:
    case TypeKind::enum_: {
      add_namespace(r.entity);
      const EntityRec& entity = w_->entities.rec(r.entity);
      if (entity.scope != EntityId::none && w_->entities.rec(entity.scope).kind == EntityKind::class_)
        add_class(entity.scope);
      if (r.kind == TypeKind::class_) {
        add_class(r.entity);
        collect_bases(r.entity);
      }
      auto visit_arg = [&](const TemplateArg& arg) {
        if (arg.kind == ast::TemplateArgKind::type) {
          visit(arg.type);
        } else if (ordinary_call && arg.kind == ast::TemplateArgKind::template_ && arg.templ != EntityId::none) {
          // [basic.lookup.argdep]/3: associate the type template itself, not a specialization.
          const EntityRec& declaration = w_->entities.rec(arg.templ);
          if (compatibility() == ast::Compatibility::clang && declaration.kind == EntityKind::alias_template) return;
          const EntityId scope = declaration.scope;
          if (scope == EntityId::none || w_->entities.rec(scope).kind == EntityKind::namespace_)
            add_namespace(arg.templ);
        }
      };
      for (const TemplateArg& arg : entity.args) {
        if (arg.kind == ast::TemplateArgKind::pack)
          std::ranges::for_each(ins().seqs.elements(arg.elems), visit_arg);
        else
          visit_arg(arg);
      }
      break;
    }
    case TypeKind::function:
      for (QualType p : r.params) visit(p);
      visit(r.inner);
      break;
    case TypeKind::member_pointer:
      visit(r.member_owner);
      visit(r.inner);
      break;
    case TypeKind::pointer:
    case TypeKind::array:
    case TypeKind::reference:
      visit(r.inner);
      break;
    default: break;
    }
  };
  for (const Ex& a : args) collect(a.type());
  return result;
}

auto Sema::with_adl(Ex callee, NameId name, std::span<const Ex> args, bool dependent_call) -> Ex {
  std::vector<ast::DeclSema> set;
  if (auto it = unqualified_.find(std::to_underlying(callee.id)); it != unqualified_.end()) set = it->second;
  bool changed = false;
  auto default_count = [&](const ast::DeclSema& d) {
    return std::ranges::count_if(found_defaults(d), [](NodeId n) { return n != NodeId::none; });
  };
  auto add_candidate = [&](const ast::DeclSema& d) {
    auto prior = std::ranges::find(set, d.entity, &ast::DeclSema::entity);
    if (prior == set.end()) {
      set.push_back(d);
      changed = true;
    } else {
      const bool more_function_defaults = d.params != prior->params && default_count(d) > default_count(*prior);
      ast::DeclSema candidate = more_function_defaults ? d : *prior;
      const ast::DeclSema& other = more_function_defaults ? *prior : d;
      if ((candidate.flags & decl_flag::template_) && candidate.template_params != other.template_params)
        candidate = with_template_defaults(candidate, std::span(&other, 1), w_->entities.rec(d.entity).scope);
      if (more_function_defaults || candidate.template_params != prior->template_params) {
        *prior = candidate;
        changed = true;
      }
    }
  };
  auto add = [&](bool at_instantiation) {
    auto associations = adl_associations(args, at_instantiation, !dependent_call);
    for (EntityId ns : associations.namespaces)
      for (const ast::DeclSema& d : q_->adl_functions(ns, name, at_instantiation)) add_candidate(d);
    for_each_associated_friend(associations, name, at_instantiation, add_candidate);
  };
  add(false);
  if (dependent_call) add(true);
  if (!changed) return callee;
  ExprInfo info{builtin(Builtin::overload_set), ValueCategory::lvalue, 0};
  Ex r = node(ast::DeclRef{info, set.front().entity}, callee.begin, callee.end, info);
  if (auto ex = explicit_args_.find(std::to_underlying(callee.id)); ex != explicit_args_.end())
    explicit_args_[std::to_underlying(r.id)] = ex->second;
  overloads_[std::to_underlying(r.id)] = std::move(set);
  return r;
}

auto Sema::initializer_list_argument(QualType t, const Braced& list) -> std::optional<Ex> {
  const auto element = initializer_list_element(t);
  if (!element) return std::nullopt;
  // An empty list has no backing array: the list's default constructor makes it empty.
  if (list.clauses.empty()) return value_init(Types::unqualified(t), list.begin, list.end);

  const QualType const_element = types().add_cv(*element, Cv::const_);
  const QualType pointer = types().pointer(const_element);
  const QualType size_type = builtin(w_->target.size_type);
  const ClassRec* record = class_rec(types().class_of(t));
  if (!record) return std::nullopt;
  for (const MemberDeclRec& member : record->members) {
    if (!member.is_ctor || member.is_template || member.is_deleted) continue;
    const TypeRec fn = types().rec(member.type);
    if (fn.variadic || fn.params.size() != 2 || types().canonical(fn.params[0]) != pointer ||
        types().canonical(fn.params[1]) != size_type)
      continue;
    const QualType array = types().array(const_element, list.clauses.size());
    Ex backing = list_init(array, list);
    if (!backing.ok()) return backing;
    Ex size = literal(size_type, w_->values.integer(size_type, list.clauses.size()),
                      ValueCategory::prvalue, list.begin, list.end);
    const InitializerListBacking parts{member.entity, Types::unqualified(t), array, backing, size};
    Ex r = initializer_list_object(parts, false);
    if (r.ok()) initializer_list_backings_.emplace(std::to_underlying(r.id), parts);
    return r;
  }
  return std::nullopt;
}

// The list viewing `b.backing`, a temporary that lives until the end of the full-expression or,
// `extended`, as long as the list object the result initializes ([dcl.init.list]/6).
auto Sema::initializer_list_object(const InitializerListBacking& b, bool extended) -> Ex {
  Ex first = rvalue(materialize(b.backing, b.array, extended));
  if (!first.ok()) return first;
  ExprInfo info{b.list, ValueCategory::prvalue, 0};
  const std::array args{at(first, b.backing.begin), at(b.size, b.backing.begin)};
  return node(ast::CtorCall{info, b.constructor, 0, b_->list(args)}, b.backing.begin, b.backing.end, info);
}

auto Sema::deduced_initializer_list(const Braced& list) -> Ex {
  const Ex failed{NodeId::none, list.begin, list.end};
  // An empty list, or a nested or designated element, deduces nothing for U ([temp.deduct.call]/1).
  if (list.clauses.empty()) {
    diag(list.begin, Diag::initializer_list_element_undeduced);
    return failed;
  }
  std::optional<QualType> element;
  for (const Braced::Clause& clause : list.clauses) {
    if (clause.list || clause.designated) {
      diag(clause.begin, Diag::initializer_list_element_undeduced);
      return failed;
    }
    if (!clause.expr.ok()) return failed;
    const auto u = deduce_placeholder(types().placeholder(false), clause.expr, clause.begin);
    if (!u) return failed;
    if (element && types().canonical(*element) != types().canonical(*u)) {
      diag(clause.begin, Diag::initializer_list_element_conflict, *u, *element);
      return failed;
    }
    if (!element) element = *u;
  }
  // [dcl.init.list]/2: the program is ill-formed if std::initializer_list is not declared.
  const auto tmpl = std_class_template("initializer_list");
  if (!tmpl) {
    diag(list.begin, Diag::initializer_list_undeclared);
    return failed;
  }
  const TemplateArg arg = templates().type_arg(*element);
  const auto type = class_template_id(*tmpl, std::span(&arg, 1), list.begin);
  if (!type) return failed;
  if (!require_complete(*type, list.begin)) return failed;
  if (auto r = initializer_list_argument(*type, list)) return *r;
  // A library std::initializer_list without the (pointer, size) constructor ycxx forms it with.
  diag(list.begin, Diag::not_supported, lex::Tk::l_brace);
  return failed;
}

auto Sema::initializer_list_candidates(QualType t, const Braced& list) -> std::vector<InitializerListCandidate> {
  std::vector<InitializerListCandidate> viable;
  if (std::ranges::any_of(list.clauses, &Braced::Clause::designated) || !types().is_class(t)) return viable;
  const ClassRec* record = class_rec(types().class_of(t));
  if (!record) return viable;
  bool default_constructor = false;
  for (const MemberDeclRec& member : record->members) {
    if (!member.is_ctor) continue;
    const TypeRec fn = types().rec(member.type);
    const Candidate candidate{member.entity, member.type, true, member.is_deleted, nullptr, member.defaults};
    const std::size_t required = candidate.required(fn.params.size());
    if (required == 0) default_constructor = true;
    // BOOTSTRAP: a constructor template whose first parameter deduces from the list's elements
    // (`template <class U> X(std::initializer_list<U>)`) is not a candidate here yet (#329).
    if (member.is_template || fn.params.empty() || required > 1) continue;
    if (member.ineligible || !trailing_constraints_satisfied(member.constraints)) continue;
    const QualType parameter = fn.params.front();
    const QualType list_type = Types::unqualified(types().canonical(types().referee(parameter)));
    const auto element = initializer_list_element(list_type);
    if (!element) continue;
    // The argument is a prvalue: a non-const lvalue reference cannot bind it ([dcl.init.ref]/5).
    if (types().is_reference(parameter) && !types().rec(parameter).rvalue_ref &&
        object_cv(types().referee(parameter)) != Cv::const_)
      continue;
    std::optional<Ics> worst = Ics{true};
    for (const Braced::Clause& clause : list.clauses) {
      Ics conversion;
      if (clause.list) {
        const auto ranked = list_ics(*clause.list, *element);
        conversion = ranked ? *ranked
                     : trial_initialization([&] { return list_init(*element, *clause.list, Construction::copy_list); }) ==
                             PointerConversion::yes
                         ? Ics{true, Ics::user_defined}
                         : Ics{};
      } else if (clause.expr.ok()) {
        // [over.ics.list]/5: an element's conversion can be user-defined.
        conversion = ics(clause.expr, *element, /*constructor_conversion=*/true);
      }
      if (!conversion.viable) {
        worst.reset();
        break;
      }
      if (better_ics(*worst, conversion)) worst = conversion;
    }
    if (worst && std::ranges::none_of(viable, [&](const InitializerListCandidate& v) { return v.list_type == list_type; }))
      viable.push_back({list_type, *worst});
  }
  // [dcl.init.list]/3.5: `{}` value-initializes a class with a default constructor.
  if (list.clauses.empty() && default_constructor) viable.clear();
  return viable;
}

auto Sema::initializer_list_construction(QualType t, const Braced& list, Construction form) -> std::optional<Ex> {
  const std::vector<InitializerListCandidate> viable = initializer_list_candidates(t, list);
  if (viable.empty()) return std::nullopt;
  // Constructors that take the same std::initializer_list<E> are ranked by `construct`; distinct
  // lists by their elements' worst conversions.
  const InitializerListCandidate* best = &viable.front();
  for (const InitializerListCandidate& v : viable)
    if (better_ics(v.worst, best->worst)) best = &v;
  for (const InitializerListCandidate& v : viable)
    if (&v != best && !better_ics(best->worst, v.worst)) {
      diag(list.begin, Diag::ambiguous_constructor, Types::unqualified(t));
      return Ex{NodeId::none, list.begin, list.end};
    }
  // [dcl.init.list]/5: a backing array of const E, copy-initialized from the elements, which
  // checks narrowing ([dcl.init.list]/3.7): a narrowing element makes the program ill-formed.
  auto argument = initializer_list_argument(best->list_type, list);
  if (!argument) return std::nullopt;
  if (!argument->ok()) return argument;
  return construct(t, {*argument}, list.begin, list.end, form);
}

auto Sema::earlier_member_access(Ex object, bool arrow, NameId name, u32 begin, u32 end) -> std::optional<Ex> {
  std::vector<ast::DeclSema> functions;
  const auto m = q_->earlier_member(name, /*type_only=*/false, &functions);
  if (!m || !object.ok()) return std::nullopt;
  if (m->kind == ast::DeclKind::enumerator) return enumerator(m->entity, m->type, begin, end);
  if (m->kind == ast::DeclKind::variable) return static_member(current_class, m->entity, m->type, begin, end);
  if (m->kind == ast::DeclKind::function) {
    if (functions.empty()) functions.push_back(*m);
    return bind_prefix_member_functions(current_class, name, functions, begin, end, object, arrow);
  }
  if (m->kind != ast::DeclKind::data_member) return std::nullopt;
  // [expr.ref]/7.2: the member's type with the object's cv-qualifiers, but a mutable member's
  // without const, an lvalue through a pointer or of an lvalue. `decltype` of the unparenthesized
  // access is the member's declared type ([dcl.type.decltype]/1.3).
  const QualType receiver = arrow ? types().pointee(object.type()) : object.type();
  Cv cv = Types::cv(receiver);
  if (m->is_mutable) cv = Types::is_volatile(receiver) ? Cv::volatile_ : Cv::none;
  const bool reference = types().is_reference(m->type);
  const QualType t = reference ? types().referee(m->type) : types().add_cv(m->type, cv);
  const auto cat = reference || arrow || object.cat() == ValueCategory::lvalue ? ValueCategory::lvalue : ValueCategory::xvalue;
  ExprInfo info{t, cat, 0, m->bit_width};
  Ex e = node(ast::DeclRef{info, m->entity}, begin, end, info);
  declared_types_[std::to_underlying(e.id)] = m->type;
  return e;
}

auto Sema::incomplete_class_member(NameId name, u32 begin, u32 end, u32 name_at, bool unqualified, bool callee, std::optional<u32> address_at) -> std::optional<Ex> {
  // A member function declarator's trailing return type: an earlier member is named through
  // `(*this)` ([expr.prim.id.general]/2, [expr.prim.this]/3).
  if (this_type && unevaluated && !address_at && q_->earlier_member(name))
    if (auto r = earlier_member_access(this_expr(begin, begin), /*arrow=*/true, name, begin, end)) return r;
  const auto bases = class_prefix_bases(current_class);
  if (unqualified && !bases.empty()) {
    // This declaration's earlier declarators, and the current one once typed, precede bases.
    if (const auto* d = own_initializer_static(name))
      return static_member(current_class, d->entity, d->type, begin, end);
    if (name == static_initializer_name_) {
      diag(begin, Diag::auto_used_in_initializer, name);
      return Ex{NodeId::none, begin, end};
    }
  }
  std::vector<ast::DeclSema> functions;
  if (auto m = q_->earlier_member(name, /*type_only=*/false, &functions)) {
    if (m->kind == ast::DeclKind::enumerator) return enumerator(m->entity, m->type, begin, end);
    // Rank mixed overloads before checking whether the selected member needs an object.
    if (m->kind == ast::DeclKind::function) {
      const auto is_static = [](const ast::DeclSema& d) { return (d.flags & decl_flag::static_) != 0 && !d.explicit_object; };
      if (!functions.empty() && std::ranges::all_of(functions, is_static))
        return decls_expr(std::move(functions), true, name, begin, end, callee);
      if (std::ranges::any_of(functions, is_static))
        return bind_prefix_member_functions(current_class, name, functions, begin, end);
      if (is_static(*m)) return decls_expr({*m}, true, name, begin, end, callee);
    }
    if (m->kind == ast::DeclKind::data_member) {
      // An address needs the field's index in the class record.
      if (address_at) {
        diag(begin, Diag::incomplete_type, types().class_type(current_class));
        return Ex{NodeId::none, begin, end};
      }
      // [expr.prim.id.general]/4: an unevaluated operand names a non-static data member without
      // an object, as in a static data member's initializer or a member's leading `decltype`
      // (#1299). Not in a static or explicit object member function's own declaration, where the
      // implicit `(*this)` is ill-formed ([expr.prim.id.general]/2 note).
      if (unevaluated && !implicit_object_forbidden)
        return unevaluated_data_member(m->entity, m->type, m->bit_width, begin, end);
    }
    if (m->kind != ast::DeclKind::variable) {
      diag(begin, Diag::member_without_object, name);
      return Ex{NodeId::none, begin, end};
    }
    return static_member(current_class, m->entity, m->type, begin, end);
  }
  if (!bases.empty()) {
    if (w_->entities.rec(current_class).has_class_tag(name)) {
      diag(begin, Diag::type_as_expression, name);
      return Ex{NodeId::none, begin, end};
    }
    if (auto m = class_member(current_class, name, begin, end, name_at, address_at, unqualified,
                              /*check_all_bases=*/true, bases)) return *m;
  }
  // A nondependent base participates in lookup while a class template (or a class nested in one)
  // is being defined ([temp.dep.type]/3).
  if (unqualified && bases.empty() && (templated() || w_->entities.rec(current_class).templ != EntityId::none)) {
    std::vector<BaseRec> nondep;
    for (const BaseRec& base : q_->defining_base_records(current_class))
      if (!base.dependent_in_pattern) nondep.push_back(base);
    if (!nondep.empty())
      if (auto m = class_member(current_class, name, begin, end, name_at, address_at, unqualified,
                                /*check_all_bases=*/true, nondep)) return *m;
  }
  return std::nullopt;
}

// [expr.sub]/1, [over.sub]/1: for a class object E1, `E1[E2...]` is `E1.operator[](E2...)`,
// whose candidates are found by class member lookup, static ones included. Otherwise the
// built-in operator takes exactly one initializer-clause that is not a braced-init-list
// ([expr.sub]/2). GCC reads further operands of the built-in operator as a comma expression.
// Built-in candidates for a class with a conversion to a pointer are not considered yet.
Ex Sema::subscript(Ex base, std::vector<Ex> args, u32 end, u32 at_) {
  const u32 begin = base.begin;
  if (!base.ok() || !std::ranges::all_of(args, &Ex::ok)) return {NodeId::none, begin, end};
  if (dependent(base) || any_dependent(args)) {
    args.insert(args.begin(), base);
    return dependent_node(args, begin, end, std::nullopt, ValueCategory::lvalue);
  }
  if (types().is_class(base.type())) {
    const EntityId c = types().class_of(base.type());
    if (!require_complete(base.type(), at_)) return {NodeId::none, begin, end};
    const NameId op = ins().names.intern("operator[]");
    if (const auto found = find_member(c, op); found && found->member && found->member->is_function) {
      if (found->ambiguous) {
        diag(at_, Diag::ambiguous_member, op, Types::unqualified(base.type()));
        return {NodeId::none, begin, end};
      }
      Ex object = base;
      // As for `operator()`: a base's non-static operator is called on that base subobject.
      if (found->owner != c && !std::ranges::all_of(member_functions(found->owner, op), &MemberDeclRec::is_static)) {
        if (!object.glvalue()) object = materialize(object, object.type(), false);
        object = to_base(object, found->owner, at_);
        if (!object.ok()) return {NodeId::none, begin, end};
      }
      Ex bound = bound_member(found->owner, op, object, false, begin, base.end, at_, c);
      return member_call(bound, std::move(args), end, at_);
    }
  }
  if (std::ranges::any_of(args, [&](const Ex& a) { return is_braced(a); })) {
    diag(at_, Diag::braced_subscript);
    return {NodeId::none, begin, end};
  }
  if (args.size() > 1 && compatibility() == ast::Compatibility::gcc) {
    diag(args[1].begin - 1, Diag::comma_subscript);
    Ex index = args.front();
    for (const Ex& next : std::span(args).subspan(1)) {
      index = binary(BinOp::comma, index, next, next.begin - 1);  // the comma before `next`
      if (!index.ok()) return {NodeId::none, begin, end};
    }
    args.assign(1, index);
  }
  if (args.size() != 1) {
    diag(at_, Diag::subscript_arguments, base.type(), u64(args.size()));
    return {NodeId::none, begin, end};
  }
  return subscript(base, args.front(), end, at_);
}

}  // namespace ycxx::sema
