// Constant evaluation in sema ([expr.const]; query-engine.md §B7; DECISIONS §4.6): an analysed
// expression becomes the L1 body of a thunk, `{ return e; }`, through `function_ir`, and the
// interpreter (ycxx.interp) runs it in constant mode inside the query that analyses the
// expression. Callees' bodies and namespace-scope variables come through `Questions`.
//
// The thunk imports the enclosing function's locals usable in constant expressions with their
// known values. Supported by-value record parameters and named automatic receivers can
// also supply an object identity while their contents remain unavailable to constant evaluation.
export module ycxx.sema:eval;

import std;
import ycxx.ast;
import ycxx.engine;
import ycxx.ir;
import ycxx.irgen;
import ycxx.interp;
import :types;
import :diag;
import :actions;

namespace ycxx::sema {

// Only named automatic aggregates use this layout. Stored records and temporaries
// have separate admission rules. Keep the profile to direct, independently laid out
// scalar fields and fixed one-dimensional scalar array fields.
const ClassRec* local_scalar_array_record(World& world, Questions& questions, QualType type) {
  Types& types = world.types;
  type = types.canonical(type);
  if (!types.is_class(type) || Types::is_volatile(type)) return nullptr;
  const EntityId entity = types.class_of(type);
  if (!questions.is_complete(entity)) return nullptr;
  const ClassRec* record = questions.classes().find(entity);
  if (!record || !Sema::is_aggregate_class(*record) || record->union_ || record->dynamic ||
      !record->bases.empty() || record->unapplied_layout || questions.class_layout_uncertain(entity) ||
      !record->destructor_usable || record->destructor != EntityId::none)
    return nullptr;
  bool has_array = false;
  for (const FieldRec& field : record->fields) {
    if (record->access_of(field.entity) != ast::Access::public_ || field.bit_width || field.no_unique_address)
      return nullptr;
    QualType leaf = types.canonical(field.type);
    if (types.is_array(leaf)) {
      const auto array = types.rec(leaf);
      if (array.bound == 0 || array.bound > std::numeric_limits<u32>::max()) return nullptr;
      leaf = types.canonical(array.inner);
      has_array = true;
    }
    if (Types::is_volatile(leaf)) return nullptr;
    if (types.is_pointer(leaf)) continue;
    if (types.is_enum(leaf)) {
      const auto* enumeration = questions.classes().find_enum(types.enum_of(leaf));
      if (!enumeration || !enumeration->underlying) return nullptr;
      leaf = *enumeration->underlying;
    }
    const auto builtin = types.builtin_of(leaf);
    if (!builtin) return nullptr;
    const auto& target = world.target;
    if (ast::is_integral(*builtin) && ast::width_of(target, *builtin) <= 128) continue;
    if (ast::is_floating(*builtin) && ast::computes(target[*builtin].format)) continue;
    return nullptr;
  }
  return has_array ? record : nullptr;
}

// Named automatic arrays of these records initialize each element's fields in order
// (`ConstantRecordLayout::flat_array_element`): nonempty nonunion aggregates without bases or a
// destructor, whose fields are all integral or enumerations.
bool ordered_record_array_element(World& world, Questions& questions, QualType type) {
  Types& types = world.types;
  type = types.canonical(type);
  if (!types.is_class(type)) return false;
  const EntityId entity = types.class_of(type);
  if (!questions.is_complete(entity)) return false;
  const ClassRec* record = questions.classes().find(entity);
  return record && Sema::is_aggregate_class(*record) && !record->union_ && record->bases.empty() &&
         record->destructor == EntityId::none && !record->fields.empty() &&
         std::ranges::all_of(record->fields, [&](const FieldRec& field) {
           return types.is_integral(field.type) || types.is_enum(field.type);
         });
}

}  // namespace ycxx::sema

export namespace ycxx::sema {

// The facts `function_ir` needs (ycxx.irgen:facts), over sema's world and questions.
class EvalFacts : public irgen::TypeFacts {
public:
  EvalFacts(World& w, Questions& q) : TypeFacts(w.ins, w.target), w_(&w), q_(&q) {
    enum_underlying = [&q](EntityId e) {
      if (const EnumRec* r = enum_record(q, e); r && r->underlying) return *r->underlying;
      return q.classes().underlying(e);
    };
    bases_of = [&q](EntityId c) {
      std::vector<EntityId> r;
      if (const ClassRec* cr = q.classes().find(c))
        for (const BaseRec& b : cr->bases) r.push_back(b.cls);
      return r;
    };
    virtual_base_index = [&q](EntityId c, EntityId base) -> std::optional<std::uint32_t> {
      const ClassRec* cr = q.classes().find(c);
      if (!cr || !cr->vbase_layout) return std::nullopt;
      const auto edge = std::ranges::find(cr->bases, base, &BaseRec::cls);
      if (edge == cr->bases.end() || !edge->virtual_) return std::nullopt;
      return cr->vbase_layout->vbase_index(base);
    };
    virtual_bases_of = [&q](EntityId c) {
      const ClassRec* cr = q.classes().find(c);
      if (cr && cr->vbase_layout) return cr->vbase_layout->virtual_bases;
      return std::vector<EntityId>{};
    };
    bit_field_width = [&q](EntityId c, std::uint32_t field) -> std::uint8_t {
      const ClassRec* r = q.classes().find(c);
      return r && field < r->fields.size() ? r->fields[field].bit_width : 0;
    };
    field_type = [&q](EntityId c, std::uint32_t field) -> std::optional<QualType> {
      const ClassRec* r = q.classes().find(c);
      return r && field < r->fields.size() ? std::optional(r->fields[field].type) : std::nullopt;
    };
    potentially_overlapping_field = [&q](EntityId c, std::uint32_t field) {
      const ClassRec* r = q.classes().find(c);
      return r && field < r->fields.size() && r->fields[field].no_unique_address;
    };
    is_union = [&q](EntityId c) {
      const ClassRec* r = q.classes().find(c);
      return r && r->union_;
    };
  }
  static constexpr bool evaluating_constants = true;
  bool uses_local_scalar_array_layout(QualType type) { return local_scalar_array_record(*w_, *q_, type) != nullptr; }
  bool uses_ordered_record_array(QualType type) { return ordered_record_array_element(*w_, *q_, type); }
  ConstId string_address(ConstId s) { return w_->values.address({}, s, 0); }
  bool is_constexpr(EntityId f) { return Sema::closure_member(*w_, f) || q_->is_constexpr(f); }
  bool is_main(EntityId) { return false; }  // `main` is never evaluated ([basic.start.main])
  std::optional<std::uint32_t> ellipsis_after(EntityId f) { return parameters_before_ellipsis(w_->entities.rec(f).type); }

  std::optional<interp::EnumLayout> constant_enum_layout(EntityId e) const {
    const EnumRec* r = enum_record(*q_, e);
    if (!r || !r->underlying) return std::nullopt;
    if (r->fixed) return interp::EnumLayout{*r->underlying, std::nullopt};

    // [dcl.enum]: the hypothetical integer type with the minimum width that holds the enumerators.
    ast::Bits128 low{}, high{};
    const bool is_signed = ast::is_signed(w_->target, *w_->types.builtin_of(*r->underlying));
    for (const EnumeratorRec& enumerator : r->enumerators) {
      if (enumerator.value == ConstId::none) return std::nullopt;
      auto bits = w_->ins.values.get<ast::VInt>(enumerator.value).bits;
      if (is_signed && ast::is_negative(bits)) {
        if (ast::wide::slt(bits, low)) low = bits;
      } else if (ast::wide::ult(high, bits)) {
        high = bits;
      }
    }
    const bool negative = ast::is_negative(low);
    auto magnitude_bits = ast::wide::bit_width(high);
    if (negative) magnitude_bits = std::max(magnitude_bits, ast::wide::bit_width(ast::wide::bit_not(low)));
    else magnitude_bits = std::max(1u, magnitude_bits);
    constexpr ast::Bits128 ones{~u64{0}, ~u64{0}};
    const auto maximum = magnitude_bits == 128 ? ones : ast::wide::bit_not(ast::wide::shl(ones, magnitude_bits));
    const auto minimum = negative ? ast::wide::bit_not(maximum) : ast::Bits128{};
    return interp::EnumLayout{*r->underlying, interp::EnumRange{minimum, maximum}};
  }

private:
  static const EnumRec* enum_record(Questions& q, EntityId e) {
    if (const EnumRec* r = q.defining_enum(e)) return r;
    return q.classes().find_enum(e);
  }

  World* w_;
  Questions* q_;
};

// A constant evaluation's outcome: whether it is constant, its value (none for a void
// expression), or why it is not (a `{N:r}` argument).
struct Evaluated {
  std::optional<ConstId> value;
  u64 reason = reason_unsupported;
  bool constant = false;
  // The expression is value-dependent ([temp.dep.constexpr]): it is evaluated when the template is
  // instantiated. Also set when instantiation gave up at its limit, which was diagnosed already.
  bool dependent = false;
  // A demanded specialization already diagnosed a type trait at its original spelling.
  bool type_trait_failure = false;
  // The global that caused this evaluation to fail already diagnosed its initializer.
  bool variable_instantiation_failure = false;
  // The selected callee already diagnosed its body.
  bool function_instantiation_failure = false;
  // An `if consteval` took its consteval edge: the value holds only where the expression is
  // manifestly constant-evaluated ([expr.const]).
  bool observed_constant_context = false;
  std::optional<engine::Loc> failure_location = std::nullopt;
  std::optional<Sema::RuntimeArgumentCall> runtime_argument_call = std::nullopt;

  bool diagnosed_failure() const {
    return type_trait_failure || variable_instantiation_failure || function_instantiation_failure;
  }
};

class Evaluator {
  struct ByteEvaluation {
    irgen::ConstantByteCapture capture;
    interp::ByteCapture result{ir::NodeId{ir::none}};
  };

public:
  Evaluator(Sema& s, Questions& q) : s_(&s), q_(&q) {}

  // A direct call to a non-constexpr function cannot initialize a constexpr reference
  // ([expr.const]). This also applies when its class argument cannot yet be evaluated (#25).
  void check_constexpr_call(Ex e) {
    while (auto paren = s_->as<ast::Paren>(e)) {
      e.id = paren->operand.id;
      e.begin += paren->operand.at;
    }
    EntityId f = EntityId::none;
    if (auto call = s_->as<ast::Call>(e)) f = call->function;
    if (auto call = s_->as<ast::MemberCall>(e)) f = call->function;
    if (auto call = s_->as<ast::AssignmentCall>(e)) f = call->function;
    if (f != EntityId::none && !Sema::closure_member(s_->world(), f) && !q_->is_constexpr(f))
      s_->diag(e.begin, Diag::not_constant, reason_arg({interp::Reason::not_constexpr, 0, {}}));
  }

  Evaluated evaluate(Ex e) { return evaluate(e, false); }
  Evaluated evaluate_constraint(Ex e, std::optional<interp::FailedIntegerComparison>& comparison) {
    return evaluate(e, false, {}, nullptr, EntityId::none, false, {}, &comparison);
  }
  Evaluated evaluate_reference_initializer(Ex e) { return evaluate(e, true); }
  // Evaluate the synthesized statements in the same frame as their result. A local iterator
  // may point into that frame even when the result is an exportable value.
  Evaluated evaluate_after(Ex e, std::span<const Ex> statements, bool reference_initializer = false) {
    return evaluate(e, reference_initializer, {}, nullptr, EntityId::none, false, statements);
  }
  Evaluated evaluate_immediate(Ex e) {
    return evaluate(e, false, {}, nullptr, EntityId::none, /*record_failure_location=*/true);
  }

  void check_local_reference_initializer(Ex e, const Evaluated& result) {
    if (result.constant || result.dependent || result.diagnosed_failure()) return;
    // A referent in this function can be constexpr-referenceable ([expr.const.init]) even
    // though the evaluator cannot export an address for its automatic storage.
    if (result.reason == reason_arg({interp::Reason::local_address, 0, {}})) return;
    if (result.reason == reason_unsupported) {
      check_constexpr_call(e);
      return;
    }
    s_->diag(e.begin, Diag::not_constant, result.reason);
  }

  // [expr.const.init]: test the destructor on the initialized object. Its mutable
  // subobjects' lifetimes are external to the hypothetical destruction expression.
  bool check_constant_destruction(QualType type, ConstId value, u32 at) {
    const EntityId destructor = s_->destructor_of(type);
    if (destructor == EntityId::none) return true;
    type = Types::unqualified(type);
    const auto fail = [&](u64 reason) {
      s_->diag(at, Diag::not_constant, reason);
      return false;
    };
    if (!q_->is_constexpr(destructor)) return fail(reason_arg({interp::Reason::not_constexpr, 0, {}}));
    if (!s_->ins().values.is<ast::VAggregate>(value)) return fail(reason_unsupported);
    const auto contents = s_->ins().seqs.elements(s_->ins().values.get<ast::VAggregate>(value).elems);
    if (s_->types().is_array(type)) {
      const auto element = s_->types().rec(type).inner;
      for (ConstId item : contents)
        if (!check_constant_destruction(element, item, at)) return false;
      return true;
    }
    Ex initializer = s_->literal(type, value, ValueCategory::prvalue, at, at);
    if (s_->is_union(type)) {
      std::vector<Ex> initializers;
      const auto variants = s_->elements(type);
      if (variants.size() != contents.size()) return fail(reason_unsupported);
      if (!contents.empty())
        initializers.push_back(s_->literal(variants.front().type, contents.front(), ValueCategory::prvalue, at, at));
      initializer = s_->list_of(type, std::move(initializers), at, at);
    }
    Ex object = s_->materialize(initializer, type, /*extended=*/false);
    if (!object.ok()) return false;
    Ex discard = s_->convert_node(object, ast::ConversionKind::to_void, s_->builtin(Builtin::void_));
    const auto checked = evaluate(discard, false, {}, nullptr, destructor);
    if (checked.constant) return true;
    return checked.diagnosed_failure() ? false : fail(checked.reason);
  }

  // The two accessors see the same receiver, including its original cv and value category.
  std::optional<std::string> evaluate_bytes(Ex receiver) {
    if (!receiver.ok()) return std::nullopt;
    if (!receiver.glvalue()) receiver = s_->materialize(receiver, receiver.type(), false);
    if (!receiver.ok()) return std::nullopt;
    struct RestoreLocals {
      Sema& sema;
      std::size_t first;
      ~RestoreLocals() { sema.discard_local_declarations(first); }
    } restore{*s_, s_->locals().size()};
    const u32 at = receiver.begin;
    const u32 local = s_->declare_local(s_->no_name(), receiver.type(), 0, at);
    Ex object = s_->node(ast::LocalRef{receiver.info, local}, at, receiver.end, receiver.info);
    auto accessor = [&](std::string_view name, QualType type) {
      Ex callee = s_->member(object, false, s_->ins().names.intern(name), receiver.end, at, at);
      if (!callee.ok()) return callee;
      return s_->convert(s_->call(callee, {}, receiver.end, at), type, at);
    };
    Ex size = accessor("size", s_->builtin(s_->world().target.size_type));
    if (!size.ok()) return std::nullopt;
    const auto character = s_->types().add_cv(s_->builtin(Builtin::char_), Cv::const_);
    Ex data = accessor("data", s_->types().pointer(character));
    if (!data.ok()) return std::nullopt;

    auto commit = [&](Ex e) { return s_->builder().commit(Sema::at(e, 0)); };
    ByteEvaluation bytes{{commit(receiver), commit(size), commit(data), local}};
    const Evaluated value = evaluate(s_->void_prvalue(at, receiver.end), false, {}, &bytes);
    if (!value.constant || !bytes.result.bytes) {
      if (!value.type_trait_failure && !(value.dependent && q_->instantiation_gave_up()))
        s_->diag(at, Diag::not_constant, value.reason);
      return std::nullopt;
    }
    return std::move(bytes.result.bytes);
  }

private:
  // Evaluates `e` as a core constant expression, then checks the result is a permitted result
  // ([expr.const]). The result for a reference initializer is a pointer to the bound object.
  Evaluated evaluate(Ex e, bool reference_initializer,
                     irgen::FunctionInput::InitializedFields initialized_fields = {}, ByteEvaluation* bytes = nullptr,
                     EntityId constant_destructor = EntityId::none, bool record_failure_location = false,
                     std::span<const Ex> statements = {},
                     std::optional<interp::FailedIntegerComparison>* failed_integer_comparison = nullptr) {
    if (!e.ok()) return {};
    if (s_->dependent(e)) return {std::nullopt, reason_unsupported, false, true};
    if (!reference_initializer && statements.empty())
      if (auto value = tag_initializer_constant(e)) return {*value, 0, true};
    if (reference_initializer) {
      if (!e.glvalue()) return {};
      // The built-in address of the bound glvalue, without resolving operator& ([dcl.init.ref]).
      ExprInfo info{s_->types().pointer(e.type()), ValueCategory::prvalue, 0};
      e = s_->node(ast::Unary{info, ast::UnaryOp::address_of, Sema::at(e, e.begin)}, e.begin, e.end, info);
    } else if (e.glvalue()) e = s_->rvalue(e);
    if (!e.ok()) return {};
    if (s_->dependent(e)) return {std::nullopt, reason_unsupported, false, true};
    ast::Interners& in = s_->ins();
    if (s_->types().is_member_pointer(e.type())) {
      // Read a direct member pointer constant from the expression. Its value retains the field
      // identity or typed null for later constant evaluation.
      while (auto p = s_->as<ast::Paren>(e)) e.id = p->operand.id;
      if (auto lit = s_->as<ast::Literal>(e); lit && in.values.is<ast::VMemberPtr>(lit->value))
        return {lit->value, 0, true};
      return {};
    }
    ast::Child root = s_->builder().commit(ast::Child{e.id, 0});
    const ast::Red expression(in.ast, root.id, e.begin);
    NodeId virtual_object = NodeId::none;
    if (expression.is<ast::ImmediateVirtualCall>())
      virtual_object = expression.get<ast::ImmediateVirtualCall>().object.id;
    if (expression.is<ast::VirtualMemberCall>()) {
      const auto call = expression.get<ast::VirtualMemberCall>();
      if (in.seqs.at(call.selection, 0).function != EntityId::none) virtual_object = call.object.id;
    }
    const auto virtual_receiver = direct_local_receiver(in.ast, virtual_object);
    if (reference_initializer && irgen::materializes_temporary(in.ast, root.id))
      return {std::nullopt, reason_arg({interp::Reason::local_address, 0, {}})};
    NodeId ret = in.intern(ast::Return{root}, e.width());
    NodeId body_root = ret;
    u32 body_offset = 0;
    if (!statements.empty()) {
      body_offset = e.begin;
      u32 body_end = e.end;
      for (const Ex& statement : statements) {
        body_offset = std::min(body_offset, statement.begin);
        body_end = std::max(body_end, statement.end);
      }
      std::vector<ast::Child> body;
      for (const Ex& statement : statements) body.push_back(Sema::at(statement, body_offset));
      const Ex return_value = s_->node(ast::Return{Sema::at(e, e.begin)}, e.begin, e.end);
      body.push_back(Sema::at(return_value, body_offset));
      const Ex compound = s_->node(ast::Compound{s_->builder().list(body)}, body_offset, body_end);
      body_root = s_->builder().commit(Sema::at(compound, body_offset)).id;
    }
    std::vector<ast::LocalRec> locals(s_->locals().begin(), s_->locals().end());
    auto local_values = s_->local_values();
    std::vector<std::optional<ConstId>> filtered_values;
    std::vector<u32> opaque_record_locals;
    std::vector<u32> discardable_reference_parameters;
    // An object of unknown value is imported only for a local the expression names, a lambda's
    // capture included ([expr.const]). A class template's member function can have parameters of
    // the current instantiation, which has no object to import while the template is defined
    // ([temp.dep.type]); `if constexpr (true)` there names none of them (#2564).
    std::vector<bool> named(locals.size());
    std::vector<bool> member_receivers(locals.size());
    const auto mark_named = [&](this const auto& self, const ast::Red& node) -> void {
      if (node.is<ast::LocalRef>())
        if (const u32 local = node.get<ast::LocalRef>().local; local < named.size()) named[local] = true;
      if (s_->in_function_body && node.is<ast::MemberCall>()) {
        if (const auto local = direct_local_receiver(in.ast, node.get<ast::MemberCall>().object.id);
            local && *local < member_receivers.size())
          member_receivers[*local] = true;
      }
      node.for_each_child(self);
    };
    if (statements.empty()) mark_named(expression);
    else mark_named(ast::Red(in.ast, body_root, body_offset));
    for (std::size_t i = 0; i < locals.size(); ++i) {
      auto& l = locals[i];
      const bool parameter = (l.flags & local_flag::parameter) &&
                             !(l.flags & (ast::local_flag::requires_parameter | local_flag::default_argument_parameter));
      if (s_->types().is_class(l.type)) {
        if (i < local_values.size() && local_values[i]) {
          if (!importable_local_record(l.type, local_values[i])) {
            if (filtered_values.empty()) filtered_values.assign(local_values.begin(), local_values.end());
            filtered_values[i].reset();
          }
        } else if (s_->in_function_body) {
          const bool named_receiver = (virtual_receiver == i || member_receivers[i]) &&
                                      l.entity == EntityId::none && l.name != s_->no_name() &&
                                      !(l.flags & ast::local_flag::structured_binding) &&
                                      s_->as<ast::LocalVar>({l.decl}).has_value();
          if ((parameter || named_receiver) && named[i] &&
              (importable_local_record(l.type, std::nullopt) || (virtual_receiver == i && opaque_dynamic_record(l.type))))
            opaque_record_locals.push_back(static_cast<u32>(i));
        }
      } else if (parameter && s_->in_function_or_lambda_body() && l.name != s_->no_name() &&
                 s_->types().is_reference(l.type) && s_->types().is_class(s_->types().referee(l.type))) {
        discardable_reference_parameters.push_back(static_cast<u32>(i));
        // The reference binds an unspecified object whose dynamic type is constexpr-unknown
        // ([expr.const]): its address and non-virtual member functions can be used, not its value.
        if (named[i] && evaluation_record_layout(s_->types().referee(l.type)))
          opaque_record_locals.push_back(static_cast<u32>(i));
      }
      l.decl = NodeId::none;  // drafts of the enclosing frame
      // In a template's definition a local of dependent type has no object yet; a non-dependent
      // expression cannot name it, so it stands as an `int` outside its lifetime.
      // So does a variable whose initializer is being read to deduce its placeholder type.
      if (s_->types().is_dependent(l.type) || s_->types().has_placeholder(l.type)) l.type = s_->builtin(Builtin::int_);
    }
    if (!filtered_values.empty()) local_values = filtered_values;
    ast::DeclSema thunk{};
    thunk.entity = EntityId::none;
    thunk.type = s_->types().function(Types::unqualified(e.type()), {}, false, LangLinkage::cxx);
    thunk.params = in.intern_seq(std::span<const ast::ParamSema>{});
    thunk.template_params = in.intern_seq(std::span<const ast::TemplateParamSema>{});
    irgen::FunctionInput input{EntityId::none, thunk,
                               ast::BodySema{body_root, in.intern_seq(std::span<const ast::LocalRec>(locals)),
                                             in.intern_seq(std::span<const ast::ExpansionRec>{}), in.intern_seq(std::span<const u32>{}),
                                             ast::QualType{}, 0, in.intern_seq(std::span<const ast::ClosureDef>{})},
                               s_->item(), body_offset, true, local_values};
    input.initialized_fields = initialized_fields;
    input.opaque_record_locals = opaque_record_locals;
    input.discardable_reference_parameters = discardable_reference_parameters;
    EvalFacts facts(s_->world(), *q_);
    auto body = bytes ? irgen::constant_byte_capture_ir(in, input, facts, bytes->capture) : irgen::function_ir(in, input, facts);
    if (!body) return {};
    if (bytes) bytes->result.site = bytes->capture.site;
    Host host{q_, this, record_failure_location};
    interp::Config config{
        .compatibility = q_->compatibility(),
        .enum_layout = [&facts](EntityId e) { return facts.constant_enum_layout(e); },
        .record_layout = [this](QualType t) { return evaluation_record_layout(t); },
        .local_scalar_array_layout = [this](QualType t) { return local_scalar_array_layout(t); },
        .virtual_target = [this](EntityId selected, EntityId receiver, EntityId dynamic, bool immediate) {
          return virtual_target(selected, receiver, dynamic, immediate);
        },
        .constant_destructor = constant_destructor,
        .failed_integer_comparison = failed_integer_comparison};
    interp::Outcome out = interp::evaluate(host, in, s_->world().target, body->body, EntityId::none, {}, std::move(config),
                                            bytes ? &bytes->result : nullptr).run();
    if (out.status != interp::Outcome::Status::value) {
      Evaluated result{std::nullopt};
      result.variable_instantiation_failure = out.failure.global != EntityId::none &&
                                              q_->variable_instantiation_failed(out.failure.global);
      result.type_trait_failure = host.type_trait_failure;
      result.function_instantiation_failure = host.function_instantiation_failure;
      if (result.type_trait_failure) return result;
      if (q_->instantiation_gave_up()) {
        result.dependent = true;
        return result;
      }
      interp::Failure f = out.failure;
      // A missing interpreter operation may hide a binding that requires static initialization.
      if (reference_initializer && (f.reason == interp::Reason::unsupported || f.reason == interp::Reason::unsupported_constant ||
                                    f.reason == interp::Reason::callee_unsupported))
        return result;
      // A selected default can also read a field before its lifetime has begun.
      if (f.reason == interp::Reason::outside_lifetime && initialized_fields.owner == EntityId::none &&
          !f.stack.empty() && f.stack[0].function == EntityId::none)
        f.reason = interp::Reason::not_usable;
      result.reason = reason_arg(f);
      if (!f.stack.empty() && !result.diagnosed_failure()) {
        result.failure_location = host.failure_location(f.stack.front());
        if (record_failure_location && f.reason == interp::Reason::not_constexpr)
          result.runtime_argument_call = runtime_argument_call(*body, expression, f.stack.front());
      }
      return result;
    }
    if (out.values.empty() && s_->types().is_void(e.type())) return {std::nullopt, 0, true};
    if (out.values.size() != 1) return {};
    const interp::Result& value = out.values[0];
    if (reference_initializer && value.kind == interp::Result::Kind::null)
      return {std::nullopt, reason_arg({interp::Reason::null_access, 0, {}})};
    if (reference_initializer && value.past)
      return {std::nullopt, reason_arg({interp::Reason::past_end_access, 0, {}})};
    Evaluated result = constant(value);
    result.observed_constant_context = out.observed_constant_context;
    return result;
  }

  // Match the failed instruction in the entry thunk to a written direct call in
  // the immediate invocation. The thunk's debug offsets start at that expression.
  std::optional<Sema::RuntimeArgumentCall> runtime_argument_call(
      const irgen::FunctionIr& thunk, const ast::Red& expression, interp::Site site) {
    if (site.function != EntityId::none || !expression.is<ast::Call>()) return std::nullopt;
    const auto node = ir::raw(site.node);
    if (node >= thunk.debug.loc.size() || thunk.body.node(site.node).op != ir::Op::call) return std::nullopt;
    const auto source = thunk.debug.loc[node];
    if (source.item != s_->item() || !source.offset || source.offset >= expression.width()) return std::nullopt;
    const EntityId function{u32(thunk.body.imms_of(site.node).front())};
    if (function == EntityId::none || function == expression.get<ast::Call>().function) return std::nullopt;
    const u32 at = expression.offset() + source.offset;
    std::optional<Sema::RuntimeArgumentCall> found;
    expression.find(at, [&](const ast::Red& leaf) {
      std::optional<Sema::RuntimeArgumentCall> candidate;
      for (auto cursor = &leaf; cursor; cursor = cursor->parent()) {
        // An omitted default is pinned to the invocation, but its tokens belong
        // to the declaration rather than the expression under review.
        if (cursor->is<ast::DefaultArg>()) return;
        if (!candidate && cursor->offset() == at && cursor->end() <= expression.end() &&
            cursor->is<ast::Call>() && cursor->get<ast::Call>().function == function)
          candidate = Sema::RuntimeArgumentCall{function, {s_->diagnostic_location(at), cursor->width()}};
      }
      found = candidate;
    });
    return found;
  }

public:
  // L1 can materialize this array shape as a field of a constant record.
  static bool constant_record_char_array(Types& types, QualType type) {
    if (!types.is_array(type)) return false;
    const TypeRec array = types.rec(type);
    const QualType element = types.canonical(array.inner);
    return array.bound_value != ConstId::none && !Types::is_volatile(element) && types.is(element, Builtin::char_);
  }

  // An aggregate initializer is constant when each of its elements is constant ([expr.const]).
  Evaluated evaluate_initializer(Ex e, bool zero_default = true) {
    return evaluate_initializer(e, zero_default, {});
  }

private:
  Evaluated evaluate_initializer(Ex e, bool zero_default, irgen::FunctionInput::InitializedFields initialized_fields) {
    if (auto value = tag_initializer_constant(e)) return {*value, 0, true};
    if (const auto literal = s_->as<ast::Literal>(e);
        literal && s_->types().is_array(e.type()) && s_->ins().values.is<ast::VAggregate>(literal->value))
      return {literal->value, 0, true};
    if (const auto list = s_->as<ast::InitList>(e)) {
      const auto clauses = s_->list_elements(e);
      // Elements another frame analysed and did not hand over cannot be read here (#118).
      if (clauses.size() != list->elems.size) return {};
      EntityId owner = EntityId::none;
      if (std::ranges::any_of(clauses, [&](Ex clause) { return s_->as<ast::DefaultMemberInit>(clause).has_value(); }) &&
          constant_record_layout(s_->types().add_cv(e.type(), Cv::const_)))
        owner = s_->types().class_of(e.type());
      std::vector<ConstId> elements;
      elements.reserve(clauses.size());
      bool observed = false;
      // A reference member's value is the address of the object it is bound to ([dcl.init.ref]).
      const auto targets = s_->types().is_class(e.type()) ? s_->elements(e.type()) : std::vector<Sema::Element>{};
      for (const Ex& element : clauses) {
        irgen::FunctionInput::InitializedFields fields;
        if (owner != EntityId::none && s_->as<ast::DefaultMemberInit>(element)) fields = {owner, elements};
        const std::size_t index = elements.size();
        Evaluated result;
        if (index < targets.size() && s_->types().is_reference(targets[index].type)) {
          Ex bound = element;
          if (auto dmi = s_->as<ast::DefaultMemberInit>(element)) bound = {dmi->init.id, element.begin, element.end, element.info};
          result = evaluate(bound, true, fields);
        } else {
          result = evaluate_initializer(element, zero_default, fields);
        }
        if (!result.value) return result;
        observed |= result.observed_constant_context;
        elements.push_back(*result.value);
      }
      Evaluated aggregate{s_->world().values.aggregate(e.type(), elements), 0, true};
      aggregate.observed_constant_context = observed;
      return aggregate;
    }
    if (auto dmi = s_->as<ast::DefaultMemberInit>(e))
      return evaluate_initializer({dmi->init.id, e.begin, e.end, e.info}, zero_default, initialized_fields);
    if (s_->as<ast::ValueInit>(e) || (zero_default && s_->as<ast::DefaultInit>(e))) {
      if (auto value = zero_constant(e.type())) return {*value, 0, true};
      return {};
    }
    if (s_->types().is_class(e.type()) && !constant_record_layout(e.type())) return {};
    return evaluate(e, false, initialized_fields);
  }

public:
  // [dcl.attr.annotation], [meta.reflection.result]: reflect_constant takes its operand by value
  // and requires a valid constant template argument of the deduced structural type.
  std::optional<ConstId> evaluate_annotation(Ex expression, QualType type) {
    if (s_->dependent(expression)) {
      s_->diag(expression.begin, Diag::annotation_not_supported);
      return std::nullopt;
    }
    bool supported = true;
    if (!structural_annotation_type(type, supported)) {
      s_->diag(expression.begin, Diag::annotation_invalid_type);
      return std::nullopt;
    }
    if (!supported || (s_->types().is_class(type) && !s_->is_aggregate(type))) {
      s_->diag(expression.begin, Diag::annotation_not_supported);
      return std::nullopt;
    }
    while (auto paren = s_->as<ast::Paren>(expression)) {
      expression = {paren->operand.id, expression.begin + paren->operand.at, expression.end, paren->info};
    }
    const Evaluated result = evaluate_initializer(expression);
    if (!result.value) {
      if (!result.type_trait_failure) s_->diag(expression.begin, Diag::not_constant, result.reason);
      return std::nullopt;
    }
    if (!annotation_argument_value(*result.value)) {
      s_->diag(expression.begin, Diag::annotation_invalid_type);
      return std::nullopt;
    }
    return result.value;
  }

private:
  // [temp.param] requires structural members of a literal class. The aggregate evaluator
  // stores element values. It has no active-union-member or reference identity and does not
  // evaluate a written destructor.
  bool structural_annotation_type(QualType type, bool& supported) {
    auto& types = s_->types();
    if (Types::is_volatile(types.canonical(type))) return false;
    if (types.is_scalar(type)) return true;
    if (types.is_reference(type)) {
      supported = false;
      return !types.rec(type).rvalue_ref;
    }
    if (types.is_array(type)) return structural_annotation_type(types.rec(type).inner, supported);
    if (!types.is_class(type)) return false;
    const ClassRec* record = s_->class_rec(types.class_of(type));
    if (!record || record->polymorphic || !record->destructor_usable || record->copy_deleted) return false;
    if (record->destructor != EntityId::none && !q_->is_constexpr(record->destructor)) return false;
    supported &= !record->union_ && record->destructor == EntityId::none;
    return std::ranges::all_of(record->bases, [&](const BaseRec& base) {
      return base.access == ast::Access::public_ &&
             structural_annotation_type(types.class_type(base.cls), supported);
    }) && std::ranges::all_of(record->fields, [&](const FieldRec& field) {
      return record->access_of(field.entity) == ast::Access::public_ && !field.mutable_ &&
             structural_annotation_type(field.type, supported);
    });
  }

  bool annotation_argument_value(ConstId value) {
    const auto& values = s_->ins().values;
    if (values.is<ast::VLvalue>(value)) {
      const auto address = values.get<ast::VLvalue>(value);
      // A constituent pointer cannot refer to a string literal or to an immediate function
      // ([temp.arg.nontype], [expr.const]).
      if (values.is<ast::VString>(address.base)) return false;
      if (values.is<ast::VEntity>(address.base))
        return !q_->is_immediate_function(values.get<ast::VEntity>(address.base).entity);
      return true;
    }
    if (values.is<ast::VAggregate>(value)) {
      const auto aggregate = values.get<ast::VAggregate>(value);
      return std::ranges::all_of(s_->ins().seqs.elements(aggregate.elems),
                                 [this](ConstId element) { return annotation_argument_value(element); });
    }
    return true;
  }

  std::optional<ConstId> tag_initializer_constant(Ex e) {
    if (!s_->is_defaulted_tag_initializer(e)) return std::nullopt;
    // The empty record value describes storage for the non-aggregate tag. Sema has already
    // selected its constructor, including the checks for access and explicitness.
    return s_->world().values.aggregate(e.type(), {});
  }

  // The value of a zero-initialized object of type `t` ([dcl.init.general]).
  std::optional<ConstId> zero_constant(QualType t, bool raw_union_member = false) {
    Types& types = s_->types();
    Values& values = s_->world().values;
    // [dcl.init.general]: value-initialization by a trivial default constructor is zero-initialization.
    const ClassRec* record = types.is_class(t) ? s_->class_rec(types.class_of(t)) : nullptr;
    if (s_->is_aggregate(t) || (record && record->trivial_defaulted_default_ctor && constant_record_layout(t))) {
      raw_union_member = raw_union_member || (s_->is_union(t) && s_->compatibility() == ast::Compatibility::gcc);
      std::vector<ConstId> elements;
      for (const Sema::Element& element : s_->elements(t)) {
        auto value = zero_constant(element.type, raw_union_member);
        if (!value) return std::nullopt;
        elements.push_back(*value);
      }
      return values.aggregate(t, elements);
    }
    if (raw_union_member && types.is_class(t)) {
      const auto layout = constant_record_layout(t);
      if (!layout) return std::nullopt;
      std::vector<ConstId> elements;
      elements.reserve(layout->fields.size());
      for (const auto& field : layout->fields) {
        auto value = zero_constant(field.type, true);
        if (!value) return std::nullopt;
        elements.push_back(*value);
      }
      return values.aggregate(t, elements);
    }
    if (types.is_pointer(t) || types.is(t, Builtin::nullptr_t)) return values.null_pointer(t);
    if (types.is_member_pointer(t) && !types.is_function(types.rec(t).inner))
      return s_->ins().intern_value(ast::VMemberPtr{Types::unqualified(types.canonical(t))});
    if (types.is_enum(t)) return values.integer(s_->underlying_of(t), 0);
    if (types.is_integral(t) || types.is_bit_int(t)) return values.integer(Types::unqualified(t), 0);
    if (types.is_value_floating(t))
      return ast::float_value(s_->ins(), s_->world().target, Types::unqualified(t), ast::Bits128{});
    return std::nullopt;
  }

  // Use the same field order and layout as initialization and native member access.
  std::optional<interp::ConstantRecordLayout> constant_record_layout(QualType type) {
    Types& types = s_->types();
    type = types.canonical(type);
    if (!types.is_class(type) || Types::is_volatile(type)) return std::nullopt;
    const EntityId entity = types.class_of(type);
    const ClassRec* record = s_->class_rec(entity);
    // An aggregate, a class with no user-declared constructor, whose implicit default
    // constructor runs its default member initializers ([class.default.ctor]/4), a closure type,
    // whose captures its lambda-expression initializes ([expr.prim.lambda.capture]/15), or a class
    // a constructor initializes ([class.ctor]): its fields are its value whatever their access, as
    // in `std::formatter`'s private state (#2530). Only a polymorphic class has more.
    const bool aggregate = s_->is_aggregate(type);
    // An unnamed union with a nontrivially destructible variant has a deleted destructor: only an
    // enclosing class, which manages the variant's lifetime itself, holds one (#2135).
    const bool unnamed_union = record && record->union_ && s_->ins().names.spelling(s_->world().entities.rec(entity).name).empty();
    if (!record || record->polymorphic ||
        (record->union_ && !aggregate) || record->dynamic || record->vbase_layout ||
        std::ranges::any_of(record->bases, &BaseRec::virtual_) || record->unapplied_layout ||
        q_->class_layout_uncertain(entity) ||
        (!record->destructor_usable && !unnamed_union) ||
        (record->destructor != EntityId::none && !q_->is_constexpr(record->destructor)))
      return std::nullopt;
    const auto layout = s_->class_layout(entity);
    if (!layout) return std::nullopt;

    interp::ConstantRecordLayout result{layout->size, {}};
    // Nonvirtual base subobjects precede the members, as in aggregate initialization
    // ([dcl.init.aggr]/2) and construction ([class.base.init]/13).
    if (layout->base_offsets.size() != record->bases.size()) return std::nullopt;
    for (std::size_t i = 0; i < record->bases.size(); ++i) {
      const EntityId base = record->bases[i].cls;
      const QualType base_type = types.add_cv(types.class_type(base), Types::cv(type));
      const auto base_layout = constant_record_layout(base_type);
      if (!base_layout) return std::nullopt;
      result.bases.push_back({base, base_type, layout->base_offsets[i], base_layout->size});
    }
    // This profile needs only member lifetimes in complete aggregate initialization order.
    result.flat_array_element = aggregate && ordered_record_array_element(s_->world(), *q_, type);
    // The currently supported union aggregate initializer gives a value to its first
    // variant only. Its other variants share storage without supplying constant values.
    const std::size_t fields = record->union_ ? std::min<std::size_t>(record->fields.size(), 1) : record->fields.size();
    // [expr.const] Retain declarations for inactive variants so that
    // address formation and lvalue-to-rvalue conversion remain distinct.
    // These variants never participate in filling or capturing the value.
    for (std::size_t i = fields; i < record->fields.size(); ++i) {
      const auto& field = record->fields[i];
      result.inactive_union_members.push_back(
          {s_->field_access_type(field, type), layout->offsets[i], field.mutable_, field.bit_width});
    }
    result.fields.reserve(fields);
    for (std::size_t i = 0; i < fields; ++i) {
      const FieldRec& field = record->fields[i];
      const bool unsupported_bitfield =
          field.bit_width && (field.entity == EntityId::none || field.bit_width > 64);
      if (unsupported_bitfield || field.no_unique_address || !constant_record_field(field.type))
        return std::nullopt;
      // Preserve the enum type in the field path. The interpreter decodes its underlying value.
      // A reference member holds its referent's address, read through a pointer ([expr.ref]).
      const QualType access = types.is_reference(field.type) ? types.pointer(types.referee(field.type))
                                                              : s_->field_access_type(field, type);
      result.fields.push_back({access, layout->offsets[i], field.mutable_, field.bit_width});
    }
    return result;
  }

  std::optional<interp::ConstantRecordLayout> local_scalar_array_layout(QualType type) {
    const auto* record = local_scalar_array_record(s_->world(), *q_, type);
    if (!record) return std::nullopt;
    const auto layout = s_->class_layout(s_->types().class_of(type));
    if (!layout) return std::nullopt;
    interp::ConstantRecordLayout result{layout->size, {}};
    result.fields.reserve(record->fields.size());
    for (std::size_t i = 0; i < record->fields.size(); ++i) {
      const FieldRec& field = record->fields[i];
      result.fields.push_back({s_->field_access_type(field, type), layout->offsets[i], field.mutable_});
    }
    return result;
  }

  // Dynamic layouts are available only for live interpreter storage. A stored record
  // constant cannot represent a polymorphic object or its base subobject.
  std::optional<interp::ConstantRecordLayout> evaluation_record_layout(QualType type) {
    Types& types = s_->types();
    type = types.canonical(type);
    if (!types.is_class(type) || Types::is_volatile(type)) return std::nullopt;
    const EntityId entity = types.class_of(type);
    const ClassRec* record = s_->class_rec(entity);
    if (!record || !record->dynamic) return constant_record_layout(type);
    if (!q_->classes().constexpr_dynamic_default(entity) || q_->class_layout_uncertain(entity)) return std::nullopt;
    const auto layout = s_->class_layout(entity);
    if (!layout) return std::nullopt;
    interp::ConstantRecordLayout result{.size = layout->size, .dynamic = true};
    // The interpreter models one primary base subobject (#1154 does not extend it).
    if (record->bases.size() > 1) return std::nullopt;
    if (!record->bases.empty()) {
      const EntityId base = record->bases.front().cls;
      const auto base_layout = s_->class_layout(base);
      if (!base_layout || q_->class_layout_uncertain(base)) return std::nullopt;
      const QualType base_type = types.add_cv(types.class_type(base), Types::cv(type));
      result.primary_base = interp::ConstantRecordBase{base, base_type, layout->base_offsets.front(), base_layout->size};
    }
    return result;
  }

  bool opaque_dynamic_record(QualType type) {
    const auto layout = evaluation_record_layout(type);
    return layout && layout->dynamic;
  }

  // The direct-base path is checked by the interpreter. Select by the override
  // edge recorded at class completion, in the context evaluating this call.
  std::optional<interp::VirtualTarget> virtual_target(EntityId selected, EntityId receiver, EntityId dynamic,
                                                      bool immediate) {
    const auto* declaration = s_->member_decl(selected);
    const auto* type = s_->class_rec(dynamic);
    const auto& entities = s_->world().entities;
    // An explicit virtual destructor call is evaluated only at run time (#765).
    if (!declaration || !declaration->is_virtual || declaration->is_dtor || declaration->is_consteval != immediate ||
        entities.rec(selected).scope != receiver || !type)
      return std::nullopt;
    if (!immediate) {
      // The ordinary slice uses namespace-scope classes admitted by dynamic layout.
      const auto namespace_class = [&](EntityId cls) {
        const EntityId scope = entities.rec(cls).scope;
        return scope == EntityId::none || entities.rec(scope).kind == EntityKind::namespace_;
      };
      if (!namespace_class(receiver) || !namespace_class(dynamic)) return std::nullopt;
    }
    if (dynamic != receiver) {
      if (type->bases.size() != 1 || type->bases.front().cls != receiver) return std::nullopt;
      const auto override = std::ranges::find(type->members, selected, &MemberDeclRec::overridden_virtual);
      if (override != type->members.end()) {
        if (override->is_consteval != immediate || override->is_pure) return std::nullopt;
        return interp::VirtualTarget{override->entity, dynamic, immediate || q_->is_constexpr(override->entity)};
      }
    }
    if (declaration->is_pure) return std::nullopt;
    return interp::VirtualTarget{selected, receiver, immediate || q_->is_constexpr(selected)};
  }

  // An ordinary dot call passes the address of its receiver. Import only that named
  // local, without evaluating its declaration or allocating slots for unrelated locals.
  static std::optional<u32> direct_local_receiver(const ast::Ast& tree, NodeId object_pointer) {
    if (!tree.is<ast::Unary>(object_pointer)) return std::nullopt;
    const auto pointer = tree.get<ast::Unary>(object_pointer);
    if (pointer.op != ast::UnaryOp::address_of) return std::nullopt;
    NodeId object = pointer.operand.id;
    while (tree.is<ast::Paren>(object)) object = tree.get<ast::Paren>(object).operand.id;
    if (tree.is<ast::LocalRef>(object)) return tree.get<ast::LocalRef>(object).local;
    return std::nullopt;
  }

  // A thunk can import addresses for supported flat records and known integral field values.
  // An immutable descriptor is also available through the host when importing a known pointer.
  bool importable_local_record(QualType type, std::optional<ConstId> value) {
    const auto& in = s_->ins();
    if (value && !in.values.is<ast::VAggregate>(*value)) return false;
    const auto layout = constant_record_layout(type);
    if (!layout) return false;
    const auto integral = [&](const auto& field) {
      return s_->types().is_integral(field.type) || s_->types().is_enum(field.type);
    };
    if (!value) return std::ranges::all_of(layout->fields, integral);
    const auto elements = in.seqs.elements(in.values.get<ast::VAggregate>(*value).elems);
    if (elements.size() != layout->fields.size()) return false;
    for (std::size_t i = 0; i < elements.size(); ++i) {
      const auto& field = layout->fields[i];
      const ConstId element = elements[i];
      if (integral(field) && in.values.is<ast::VInt>(element)) continue;
      if (!s_->types().is_pointer(field.type) || !in.values.is<ast::VLvalue>(element)) return false;
      const auto address = in.values.get<ast::VLvalue>(element);
      if (address.offset != 0 || in.seqs.size(address.path) || !in.values.is<ast::VEntity>(address.base)) return false;
      const auto* object = s_->world().entities.find(in.values.get<ast::VEntity>(address.base).entity);
      if (!object || object->constant_object == ConstId::none) return false;
    }
    return true;
  }

  bool constant_record_field(QualType type) {
    Types& types = s_->types();
    type = types.canonical(type);
    // A reference member's cell holds the address of the object or function it refers to.
    if (types.is_reference(type)) return true;
    // A field's fixed array holds its elements' cells ([dcl.array]).
    {
      while (types.is_array(type)) {
        const auto array = types.rec(type);
        if (array.bound_value == ConstId::none) return false;
        type = types.canonical(array.inner);
      }
    }
    if (Types::is_volatile(type)) return false;
    if (types.is_array(type)) return constant_record_char_array(types, type);
    if (types.is_class(type)) return constant_record_layout(type).has_value();
    if (types.is_pointer(type)) return true;
    if (types.is_enum(type)) {
      const EnumRec* enumeration = s_->enum_rec(types.enum_of(type));
      if (!enumeration || !enumeration->underlying) return false;
      type = *enumeration->underlying;
    }
    const auto b = types.builtin_of(type);
    if (!b) return false;
    const auto& target = s_->world().target;
    return *b == Builtin::nullptr_t || (ast::is_integral(*b) && ast::width_of(target, *b) <= 128) ||
           (ast::is_floating(*b) && ast::native_values(target[*b].format));
  }

  struct Host {
    Questions* q;
    Evaluator* e;
    bool record_failure_location;
    bool type_trait_failure = false;
    bool function_instantiation_failure = false;
    std::map<EntityId, std::span<const ast::Loc>> locations{};
    interp::ready<interp::Callee> body(EntityId f) {
      auto callee = e->closure_callee(f);
      if (!callee) {
        bool diagnosed = false;
        callee = q->function_ir(f, diagnosed);
        function_instantiation_failure |= diagnosed;
      }
      if (record_failure_location && !callee->locations.empty()) locations.try_emplace(f, callee->locations);
      return {*callee};
    }
    std::optional<engine::Loc> failure_location(interp::Site site) const {
      const auto found = locations.find(site.function);
      const u32 node = ir::raw(site.node);
      if (found == locations.end() || node >= found->second.size()) return std::nullopt;
      const ast::Loc loc = found->second[node];
      return engine::Loc{std::to_underlying(loc.item), loc.offset};
    }
    interp::ready<std::optional<interp::GlobalVar>> global(EntityId v) {
      auto value = q->global(v);
      type_trait_failure |= q->type_trait_instantiation_failed(v);
      if (value && value->usable && value->value && e->s_->ins().values.is<ast::VAggregate>(*value->value)) {
        // Block-scope statics also have stored initializers. Const qualification alone does
        // not make a class variable potentially constant ([expr.const]).
        Types& types = e->s_->types();
        const QualType type = types.canonical(value->type);
        const QualType leaf = types.innermost_array_element(type);
        if (Types::is_const(leaf) && e->s_->world().entities.rec(v).linkage != ast::Linkage::none &&
            (leaf == type || e->s_->is_aggregate(leaf)))
          value->record = e->constant_record_layout(leaf);
      }
      return {std::move(value)};
    }
    bool stop_requested() const { return false; }  // until the scheduler has stop tokens (#15)
  };

  // The interpreter's result as a constant (§5.5). An address must be of an object with static
  // storage duration or of a function ([expr.const]).
  Evaluated constant(const interp::Result& r) {
    Values& vs = s_->world().values;
    using K = interp::Result::Kind;
    switch (r.kind) {
    case K::integer: {
      QualType t = s_->types().is_enum(r.type) ? s_->underlying_of(r.type) : r.type;
      return {vs.integer(t, ast::Bits128{r.bits, r.hi}), 0, true};
    }
    case K::floating: return {ast::float_value(s_->ins(), s_->world().target, r.type, ast::Bits128{r.bits, r.hi}), 0, true};
    case K::null: return {vs.null_pointer(r.type), 0, true};
    case K::function: return {vs.address(r.type, vs.entity(r.entity), 0), 0, true};
    case K::aggregate: {
      std::vector<ConstId> elements;
      elements.reserve(r.elements.size());
      for (const auto& element : r.elements) {
        const Evaluated value = constant(element);
        if (!value.value) return value;
        elements.push_back(*value.value);
      }
      return {vs.aggregate(r.type, elements), 0, true};
    }
    case K::address: {
      if (r.base == interp::Base::local)
        return {std::nullopt, reason_arg({interp::Reason::local_address, 0, {}})};
      ConstId base = r.base == interp::Base::literal ? r.literal : vs.entity(r.entity);
      std::vector<u32> path;
      // Named arrays and erased pointers retain their domain even at a shared byte offset
      // ([basic.compound], [conv.ptr]).
      bool erased = s_->types().is_pointer(r.type) && s_->types().is_void(s_->types().pointee(r.type));
      if (r.base == interp::Base::global || erased) {
        for (ir::PathStep step : r.path) {
          if (step.step != ir::Step::elem)
            return {std::nullopt, reason_arg({interp::Reason::unsupported_constant, 0, {}})};
          path.push_back(step.index);
        }
      }
      return {vs.address(r.type, base, r.offset, path, r.gcc_nested_end), 0, true};
    }
    }
    return {};
  }

  // A member of a closure of the part being analysed, which is not committed yet
  // (docs/design/closures.md, decision 12): its L1 from the drafts, committed now.
  std::optional<interp::Callee> closure_callee(EntityId f) {
    for (std::size_t i = 0; i < s_->closures.size(); ++i) {
      const ast::ClosureDef& c = s_->closures[i];
      if (c.call != f && c.invoker != f && c.conversion != f) continue;
      if (c.flags & closure_flag::polymorphic_result)
        return interp::Callee{.is_constexpr = true, .unsupported = true};
      std::vector<ast::LocalRec> locals = s_->closure_locals[i];
      for (ast::LocalRec& l : locals) l.decl = NodeId::none;  // drafts
      ast::Child body = s_->builder().commit(ast::Child{Sema::closure_member_body(c, f), 0});
      Sema::ClosureMember m = Sema::closure_member_def(s_->world(), c, f, body.id, std::move(locals));
      irgen::FunctionInput input{f, m.decl, m.body, s_->item(), s_->loc_base() + c.body_begin, false, {}, m.this_type};
      EvalFacts facts(s_->world(), *q_);
      interp::Callee r;
      r.is_constexpr = true;
      auto ir = irgen::function_ir(s_->ins(), input, facts);
      if (!ir) {
        r.unsupported = true;
        return r;
      }
      owned_.push_back(std::move(*ir));
      r.body = &owned_.back().body;
      r.locations = owned_.back().debug.loc;
      return r;
    }
    return std::nullopt;
  }

  Sema* s_;
  Questions* q_;
  std::deque<irgen::FunctionIr> owned_;  // the bodies `closure_callee` made, for the evaluation
};

}  // namespace ycxx::sema
