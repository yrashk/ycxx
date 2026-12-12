// Module implementation unit for ycxx.parse: the [class.prop] facts of a class's special members.
// Kept out of parse.cppm so routine edits do not regenerate the ycxx.parse BMI.
module ycxx.parse;

import std;
import ycxx.ast;
import ycxx.engine;
import ycxx.sema;

namespace ycxx::parse {

namespace {

using sema::CopyOperation;

// How an operation's facts combine with a subobject's: any deleted selection deletes it, an
// unknown one then leaves it unknown, and a nontrivial one makes it nontrivial.
int strength(CopyOperation o) {
  switch (o) {
  case CopyOperation::eligible_trivial: return 0;
  case CopyOperation::eligible_nontrivial: return 1;
  case CopyOperation::unknown: return 2;
  case CopyOperation::ineligible: return 3;
  }
  return 2;
}

void combine(CopyOperation& into, CopyOperation from) {
  if (strength(from) > strength(into)) into = from;
}

// How the declarations of one kind of special member combine ([class.prop]/1): an unknown one
// leaves the kind unknown, a nontrivial eligible one makes it nontrivial, and it is ineligible
// only when none is eligible.
int rank(CopyOperation o) {
  switch (o) {
  case CopyOperation::ineligible: return 0;
  case CopyOperation::eligible_trivial: return 1;
  case CopyOperation::eligible_nontrivial: return 2;
  case CopyOperation::unknown: return 3;
  }
  return 3;
}

}  // namespace

// What overload resolution selects for the operation `kind` of `at.owner`'s subobject of class
// type `t` (cv-qualified as the subobject, arrays removed) when a constructor or assignment
// template of its class competes with the copy or move ([over.match.best], [over.ics.rank]): a
// copy reads an lvalue, const unless the member is mutable, and a move an xvalue. `fallback` is
// the facts of the non-template operation, for when resolution selects it. A template's
// specialization is not a copy or move operation, so selecting one makes the subobject's operation
// nontrivial ([class.copy.ctor]/11, [class.copy.assign]/9, #2079). Ineligible when resolution
// finds no function, an ambiguity, or a deleted or inaccessible function.
CopyOperation Program::resolved_subobject_operation(const SubobjectContext& at, QualType t, bool base, bool mutable_,
                                                    SpecialMember kind, CopyOperation fallback) {
  using enum CopyOperation;
  auto& types = w_->types;
  const bool assignment = kind == SpecialMember::copy_assignment || kind == SpecialMember::move_assignment;
  const bool move = kind == SpecialMember::move_constructor || kind == SpecialMember::move_assignment;
  const sema::ClassRec* sub = classes_.find(types.class_of(t));
  if (!sub) return unknown;
  ast::Builder b(w_->ins, &arena_);
  std::vector<engine::Diagnostic> diags;
  AtItem q(*this, at.item, false);
  if (at.point) q.at_point = *at.point;
  else q.own_class_complete = true;
  sema::Sema sm(*w_, b, q, diags, id(at.item), 0);
  sm.current_class = at.owner;
  sm.completing_bases = at.rec.bases;
  sm.push_scope();
  const auto object = [&](std::string_view name, QualType type) {
    const NameId n = w_->ins.names.intern(name);
    sm.declare_local(n, types.lvalue_ref(type), sema::local_flag::parameter, 0, false);
    return sm.name_expr(n, 0, 0);
  };
  const QualType from = !move && !mutable_ ? types.add_cv(t, sema::Cv::const_) : t;
  sema::Ex source = object("other", from);
  if (move) source = sm.static_cast_to(source, types.rvalue_ref(from), 0);
  const auto destination = base && sub->polymorphic ? sema::ConstructorDestination::polymorphic_base
                                                    : sema::ConstructorDestination::object;
  const sema::Ex result =
      assignment ? sm.assign(sema::Sema::AsgOp::assign, object("object", t), source, 0)
                 : sm.construct(sema::Types::unqualified(t), {source}, 0, 0, sema::Construction::direct, destination);
  sm.pop_scope();
  if (!result.ok() || sm.has_error_since(0)) {
    constexpr std::array language{
        sema::Diag::no_viable_constructor, sema::Diag::ambiguous_constructor, sema::Diag::deleted_constructor,
        sema::Diag::no_viable_function, sema::Diag::ambiguous_call, sema::Diag::class_deduction_ambiguous,
        sema::Diag::deleted_function,
        sema::Diag::private_member, sema::Diag::protected_member, sema::Diag::inaccessible_base,
        sema::Diag::const_member_assign, sema::Diag::const_member_call, sema::Diag::not_assignable,
        sema::Diag::bind_drops_qualifiers, sema::Diag::bind_to_rvalue, sema::Diag::no_conversion};
    const bool deleted = !diags.empty() && std::ranges::all_of(diags, [&](const engine::Diagnostic& d) {
      return std::ranges::any_of(language, [&](sema::Diag k) { return d.id == sema::diag_id(k); });
    });
    return deleted ? ineligible : unknown;
  }
  // The function selected; none for a copy of the representation.
  EntityId selected = EntityId::none;
  if (const auto call = sm.as<ast::CtorCall>(result)) {
    selected = call->ctor;
  } else if (const auto call = sm.as<ast::AssignmentCall>(result)) {
    selected = call->function;
  } else {
    const auto conversion = sm.as<ast::ImplicitConversion>(result);
    const auto assigned = sm.as<ast::Assign>(result);
    if (!(conversion && conversion->conversion == ast::ConversionKind::lvalue_to_rvalue) &&
        !(assigned && assigned->op == ast::AssignOp::trivial_class_copy))
      return unknown;
  }
  if (selected == EntityId::none) return fallback;
  const auto member = std::ranges::find(sub->members, selected, &sema::MemberDeclRec::entity);
  if (member != sub->members.end() && !member->is_template) return fallback;
  return w_->entities.rec(selected).templ != EntityId::none ? eligible_nontrivial : unknown;
}

// What an implicit or defaulted special member of `at.owner` selects for its subobject of class
// type `declared` (or an array of them), by the facts of that class ([class.copy.ctor]/10–11,
// [class.copy.assign]/7–9, [class.dtor]/7–8): `ineligible` when overload resolution finds a
// deleted or inaccessible function or none, `unknown` where these facts do not establish which
// function it selects. The copies read a const source (a mutable member's is not const), the
// moves an xvalue; a `TrivialCopyability`'s operations stand for the selected functions. Where a
// constructor or assignment template of the subobject's class competes, overload resolution
// decides (`resolved_subobject_operation`). GCC's facts (with `at.draft`) never select a
// template and read the subobjects' own GCC facts (`ClassRec::gcc_copyability`, #2079).
sema::TrivialCopyability Program::subobject_operations(const SubobjectContext& at, QualType declared, bool base,
                                                       bool mutable_) {
  using enum CopyOperation;
  const EntityId owner = at.owner;
  auto& types = w_->types;
  QualType t = types.canonical(declared);
  while (types.is_array(t)) t = types.canonical(types.add_cv(types.rec(t).inner, sema::Types::cv(t)));
  if (!types.is_class(t) || types.is_dependent(t)) return {};
  const bool volatile_object = sema::Types::is_volatile(t);
  const EntityId cls = types.class_of(t);
  const sema::ClassRec* sub = classes_.find(cls);
  // A closure type declares no member an error could have lost ([expr.prim.lambda.closure]).
  if (!sub || !sub->defined || (!sub->member_declarations_valid && !sub->closure)) return {};
  const sema::TrivialCopyability& facts = at.draft ? sub->gcc_copyability : sub->trivial_copyability;
  const QualType type = types.class_type(cls);
  const bool is_const = sema::Types::is_const(t);

  // Its written copy and move operations, and whether a template could compete with them.
  const sema::MemberDeclRec* copy_ctor = nullptr;
  const sema::MemberDeclRec* move_ctor = nullptr;
  const sema::MemberDeclRec* copy_assign = nullptr;
  const sema::MemberDeclRec* move_assign = nullptr;
  bool ctor_templates = false, assignment_templates = false, qualified_assignment = false;
  // A kind with several eligible declarations: which one a copy or move selects is not modelled.
  bool overloaded_ctor = false, overloaded_assignment = false;
  for (const sema::MemberDeclRec& m : sub->members) {
    if (!member_decl(m.entity)) continue;  // implicitly declared
    if (m.is_template) {
      if (at.draft) continue;
      ctor_templates |= m.is_ctor;
      assignment_templates |= m.is_function && w_->ins.names.spelling(m.name) == "operator=";
    } else if (m.ineligible) {
      // Not a candidate ([special]/6, [over.match.viable]/3).
    } else if (const auto p = copy_move_constructor_parameter(m, type)) {
      const sema::MemberDeclRec*& slot = types.rec(*p).rvalue_ref ? move_ctor : copy_ctor;
      overloaded_ctor |= slot != nullptr;
      slot = &m;
    } else if (const auto a = assignment_parameter(m, type)) {
      const sema::MemberDeclRec*& slot = types.is_reference(*a) && types.rec(*a).rvalue_ref ? move_assign : copy_assign;
      overloaded_assignment |= slot != nullptr;
      slot = &m;
      qualified_assignment |= types.rec(m.type).fn_cv != sema::Cv::none;
    }
  }

  // [class.access]: a base's protected members are accessible to the derived class's members.
  const auto accessible = [&](CopyOperation o, EntityId f) {
    if (o == unknown || o == ineligible || f == EntityId::none) return o;
    const ast::Access a = sub->access_of(f);
    if (a == ast::Access::public_ || (base && a == ast::Access::protected_) || sub->befriends(owner, w_->entities))
      return o;
    // A friend member function of the owner can be the operation itself.
    const bool member_friend = std::ranges::any_of(sub->friends, [&](EntityId e) {
      return e != EntityId::none && w_->entities.rec(e).scope == owner;
    });
    return member_friend ? unknown : ineligible;
  };
  if (volatile_object) {
    // No implicit copy or move operation takes a volatile class object: each binds a reference to
    // a cv-unqualified or const class, so the subobject has none to select. A written one could
    // take it (#641). GCC 16 copies the subobject as if it were not volatile, so its facts do too
    // (volatile-member-call-abi in docs/compatibility.toml).
    if (copy_ctor || move_ctor || copy_assign || move_assign || ctor_templates || assignment_templates) return {};
    if (!at.draft) {
      sema::TrivialCopyability selected{ineligible, ineligible, ineligible, ineligible, unknown, std::nullopt};
      selected.destructor = accessible(facts.destructor, sub->destructor_declaration());
      return selected;
    }
  }
  // The parameter of a written copy operation binds a const source, and an rvalue.
  const auto takes_const = [&](const sema::MemberDeclRec& m, bool assignment) {
    const auto function = types.rec(m.type);
    const QualType p = function.params.front();
    if (assignment && (function.fn_cv != sema::Cv::none || function.fn_ref == ast::RefQual::rvalue)) return false;
    if (!types.is_reference(p)) return assignment;  // a copy assignment operator by value
    const QualType source = types.canonical(types.referee(p));
    return sema::Types::is_const(source) && !sema::Types::is_volatile(source);
  };
  const auto moves_unqualified = [&](const sema::MemberDeclRec& m) {
    return sema::Types::cv(types.canonical(types.referee(types.rec(m.type).params.front()))) == sema::Cv::none;
  };

  const auto overloaded = [&](sema::TrivialCopyability selected) {
    if (overloaded_ctor) selected.copy_constructor = selected.move_constructor = unknown;
    if (overloaded_assignment) selected.copy_assignment = selected.move_assignment = unknown;
    return selected;
  };
  sema::TrivialCopyability selected;
  selected.destructor = accessible(facts.destructor, sub->destructor_declaration());

  // Copy construction from a const lvalue: no template is better than a copy constructor taking
  // a const reference. The implicit one takes `M&` when a subobject's copy needs it ([class.copy.ctor]/7).
  CopyOperation copy = unknown;
  if (copy_ctor) copy = takes_const(*copy_ctor, false) ? accessible(facts.copy_constructor, copy_ctor->entity) : unknown;
  else if (copy_takes_const(*sub, false)) copy = facts.copy_constructor;
  // Without a move constructor, or with a defaulted one defined as deleted, which overload
  // resolution ignores ([class.copy.ctor]/10), the copy constructor moves unless a template is better.
  const auto resolved = [&](SpecialMember kind, CopyOperation fallback) {
    return resolved_subobject_operation(at, t, base, mutable_, kind, fallback);
  };
  const auto copy_moves = [&] { return ctor_templates ? resolved(SpecialMember::move_constructor, copy) : copy; };
  selected.copy_constructor = mutable_ && ctor_templates ? resolved(SpecialMember::copy_constructor, copy) : copy;
  if (is_const) {
    selected.move_constructor = copy_moves();  // a move constructor binds no const xvalue
  } else if (move_ctor) {
    if (!moves_unqualified(*move_ctor)) selected.move_constructor = unknown;
    else if (move_ctor->is_deleted && move_ctor->defaulted == sema::CopyState::ordinary) selected.move_constructor = ineligible;
    else if (facts.move_constructor == ineligible) selected.move_constructor = copy_moves();
    else selected.move_constructor = accessible(facts.move_constructor, move_ctor->entity);
  } else {
    selected.move_constructor = facts.move_constructor == ineligible ? copy_moves() : facts.move_constructor;
  }

  // Assignment to a const object selects no copy or move assignment operator that is not const.
  if (is_const) {
    if (qualified_assignment) {
      selected.copy_assignment = selected.move_assignment = unknown;
    } else {
      selected.copy_assignment = assignment_templates ? resolved(SpecialMember::copy_assignment, ineligible) : ineligible;
      selected.move_assignment = assignment_templates ? resolved(SpecialMember::move_assignment, ineligible) : ineligible;
    }
    return overloaded(selected);
  }
  CopyOperation copy_assignment = unknown;
  if (copy_assign)
    copy_assignment = takes_const(*copy_assign, true) ? accessible(facts.copy_assignment, copy_assign->entity) : unknown;
  else if (copy_takes_const(*sub, true)) copy_assignment = facts.copy_assignment;
  const auto copy_assignment_moves = [&] {
    return assignment_templates ? resolved(SpecialMember::move_assignment, copy_assignment) : copy_assignment;
  };
  selected.copy_assignment =
      mutable_ && assignment_templates ? resolved(SpecialMember::copy_assignment, copy_assignment) : copy_assignment;
  if (move_assign) {
    const auto function = types.rec(move_assign->type);
    if (!moves_unqualified(*move_assign) || function.fn_cv != sema::Cv::none || function.fn_ref == ast::RefQual::rvalue)
      selected.move_assignment = unknown;
    else if (move_assign->is_deleted && !move_assign->explicit_defaulted_assignment) selected.move_assignment = ineligible;
    else if (facts.move_assignment == ineligible) selected.move_assignment = copy_assignment_moves();
    else selected.move_assignment = accessible(facts.move_assignment, move_assign->entity);
  } else {
    selected.move_assignment = facts.move_assignment == ineligible ? copy_assignment_moves() : facts.move_assignment;
  }
  return overloaded(selected);
}

// The facts of the completed class `cls`, defined by `item` (at `point` for a specialization), by
// the draft and as GCC gives them (`class_trivial_copyability`), and whether by the draft its
// implicit move constructor is nontrivial only because it selects a template (#2079).
void Program::record_trivial_copyability(u32 item, EntityId cls, sema::ClassRec& rec, std::optional<u32> point) {
  using enum sema::CopyOperation;
  rec.trivial_copyability = class_trivial_copyability({item, point, cls, rec, nullptr});
  rec.gcc_copyability = class_trivial_copyability({item, point, cls, rec, &rec.trivial_copyability});
  rec.move_template_nontrivial = rec.trivial_copyability.move_constructor == eligible_nontrivial &&
                                 rec.gcc_copyability.move_constructor == eligible_trivial;
}

// The special members' facts of the completed class `at.owner`, recorded as `at.rec`, from its
// written declarations and, for those implicitly declared or defaulted on their first declaration,
// from its subobjects ([class.prop], [special], [class.copy.ctor], [class.copy.assign],
// [class.dtor]).
sema::TrivialCopyability Program::class_trivial_copyability(const SubobjectContext& at) {
  using enum sema::CopyOperation;
  const EntityId cls = at.owner;
  const sema::ClassRec& rec = at.rec;
  auto& types = w_->types;
  // A specialization's members have their arguments substituted ([temp.inst]); a pattern's
  // facts wait for them.
  if (types.is_dependent(types.class_type(cls))) return {};

  // What each implicit or defaulted operation would be, from the subobjects: a virtual function or
  // base makes the constructors and assignment operators nontrivial ([class.copy.ctor]/11,
  // [class.copy.assign]/9).
  sema::TrivialCopyability implicit{eligible_trivial, eligible_trivial, eligible_trivial, eligible_trivial,
                                    eligible_trivial, std::nullopt};
  bool polymorphic = std::ranges::any_of(rec.members, &sema::MemberDeclRec::is_virtual);
  bool virtual_base = false;
  bool abstract = std::ranges::any_of(rec.members, &sema::MemberDeclRec::is_pure);
  bool class_subobjects = !rec.bases.empty();
  const auto subobject = [&](QualType type, bool base, bool mutable_) {
    sema::TrivialCopyability selected = subobject_operations(at, type, base, mutable_);
    if (rec.union_) {
      // The union's destructor is not its variant members' ([class.dtor]/8). A variant member's
      // nontrivial or deleted destructor deletes the implicit one (#2135; P3074 is #203).
      if (selected.destructor == unknown) return false;
      if (selected.destructor != eligible_trivial) implicit.destructor = ineligible;
      // A variant member's nontrivial operation deletes the union's.
      for (CopyOperation* o : {&selected.copy_constructor, &selected.move_constructor, &selected.copy_assignment,
                               &selected.move_assignment})
        if (*o == eligible_nontrivial) *o = ineligible;
    }
    combine(implicit.copy_constructor, selected.copy_constructor);
    combine(implicit.move_constructor, selected.move_constructor);
    combine(implicit.copy_assignment, selected.copy_assignment);
    combine(implicit.move_assignment, selected.move_assignment);
    // A deleted or inaccessible destructor of a subobject deletes the copy and move constructors.
    if (selected.destructor == ineligible || selected.destructor == unknown) {
      combine(implicit.copy_constructor, selected.destructor);
      combine(implicit.move_constructor, selected.destructor);
    }
    if (!rec.union_) combine(implicit.destructor, selected.destructor);
    return true;
  };
  const auto has_virtual_base = [&](this const auto& self, const sema::ClassRec& r) -> bool {
    return std::ranges::any_of(r.bases, [&](const sema::BaseRec& b) {
      const sema::ClassRec* base = classes_.find(b.cls);
      return b.virtual_ || !base || self(*base);
    });
  };
  for (const sema::BaseRec& edge : rec.bases) {
    const sema::ClassRec* base = classes_.find(edge.cls);
    if (!base || !base->defined) return {};
    polymorphic |= base->polymorphic;
    virtual_base |= edge.virtual_;
    abstract |= base->is_abstract();
    if (!subobject(types.class_type(edge.cls), true, false)) return {};
  }
  // An abstract class's virtual bases are not potentially constructed ([special]/9).
  if (abstract && has_virtual_base(rec)) return {};

  for (const auto& field : rec.fields) {
    QualType type = types.canonical(field.type);
    if (types.is_dependent(type)) return {};
    if (types.is_reference(type)) {
      if (rec.union_) return {};
      // [class.copy.ctor]/10, [class.copy.assign]/7.
      if (types.rec(type).rvalue_ref) combine(implicit.copy_constructor, ineligible);
      combine(implicit.copy_assignment, ineligible);
      combine(implicit.move_assignment, ineligible);
      continue;
    }
    while (types.is_array(type)) {
      const auto array = types.rec(type);
      if (array.bound_value == ConstId::none) return {};
      type = types.canonical(types.add_cv(array.inner, sema::Types::cv(type)));
    }
    if (types.is_class(type)) {
      class_subobjects = true;
      if (!subobject(field.type, false, field.mutable_)) return {};
      continue;
    }
    if (!types.is_scalar(type)) return {};
    if (sema::Types::is_const(type)) {
      combine(implicit.copy_assignment, ineligible);
      combine(implicit.move_assignment, ineligible);
    }
  }
  if (polymorphic || virtual_base)
    for (CopyOperation* o : {&implicit.copy_constructor, &implicit.move_constructor, &implicit.copy_assignment,
                             &implicit.move_assignment})
      combine(*o, eligible_nontrivial);
  // [class.dtor]/7: for a union, a variant member's default member initializer.
  if (rec.union_ && std::ranges::any_of(rec.fields, &sema::FieldRec::dmi)) implicit.destructor = ineligible;
  // A closure type declares no special member in its lambda's source. Its copy and move
  // constructors are defaulted, and so are its copy and move assignment operators unless the
  // lambda has a lambda-capture, which deletes the copy assignment and so leaves no move
  // assignment declared ([expr.prim.lambda.closure]/14, [class.copy.assign]/4). Its destructor
  // is implicit (/15).
  if (rec.closure) {
    const bool capture = rec.default_deleted;  // a lambda-capture, even an empty capture-default
    return {implicit.copy_constructor, implicit.move_constructor, capture ? ineligible : implicit.copy_assignment,
            capture ? ineligible : implicit.move_assignment, implicit.destructor, false};
  }

  enum Kind : u8 { copy_constructor, move_constructor, copy_assignment, move_assignment, destructor };
  sema::TrivialCopyability facts;
  std::array<bool, 5> declared{};
  const auto operation = [&](Kind k) -> CopyOperation& {
    switch (k) {
    case copy_constructor: return facts.copy_constructor;
    case move_constructor: return facts.move_constructor;
    case copy_assignment: return facts.copy_assignment;
    case move_assignment: return facts.move_assignment;
    case destructor: break;
    }
    return facts.destructor;
  };
  const auto implicit_operation = [&](Kind k) {
    switch (k) {
    case copy_constructor: return implicit.copy_constructor;
    case move_constructor: return implicit.move_constructor;
    case copy_assignment: return implicit.copy_assignment;
    case move_assignment: return implicit.move_assignment;
    case destructor: break;
    }
    return implicit.destructor;
  };
  // Whether any declaration of kind `k` has satisfied constraints, for Clang's facts below.
  std::array<bool, 5> satisfied{};
  const bool clang = compatibility() == ast::Compatibility::clang;
  // A written declaration of kind `k`: deleted, defaulted on its first declaration (the implicit
  // operation, unless its declaration deletes it), or user-provided. A defaulted copy from a
  // non-const reference can select other operations of the subobjects than the implicit one. A
  // declaration that is not eligible ([special]/6) is still declared, and counts for nothing else:
  // a kind's operation is the eligible declarations', nontrivial if any of them is, and ineligible
  // when none is ([class.prop]/1).
  const auto written = [&](Kind k, const sema::MemberDeclRec& member, bool would_delete, bool other_source = false) {
    if (types.is_dependent(member.type)) return false;
    const auto decl = member_decl(member.entity);
    const auto first = decl ? decl_sema(*decl) : std::nullopt;
    if (!first) return false;
    // A specialization's constraints were checked for eligibility (`eligible_special_members`).
    const bool constrained = first->constraint != NodeId::none || first->constraints != ConstId::none;
    if (constrained && member.constraints == ConstId::none) return false;
    const bool first_of_kind = !declared[k];
    declared[k] = true;
    CopyOperation o = ineligible;
    bool user_provided = false;
    const bool unsatisfied =
        constrained && !this->satisfied(member.constraints, at.point.value_or(end())).value_or(true);
    satisfied[k] |= !unsatisfied;
    if (member.ineligible) {
      o = ineligible;
    } else if (member.is_deleted && member.defaulted == sema::CopyState::ordinary &&
               !member.explicit_defaulted_assignment) {
      // [dcl.fct.def.default]/5: defaulting after the in-class declaration is user-provided.
      o = ineligible;
    } else if (defaulted_member_definition(index(decl->item), *first)) {
      o = would_delete ? ineligible : other_source ? unknown : implicit_operation(k);
      // A virtual destructor is not trivial ([class.dtor]/8).
      if (k == destructor && member.is_virtual) combine(o, eligible_nontrivial);
    } else {
      o = eligible_nontrivial;
      user_provided = true;
    }
    // [class.dtor]/4: the selected destructor is the eligible one.
    if (k == destructor && (first_of_kind || o != ineligible)) facts.destructor_user_provided = user_provided;
    CopyOperation& kind = operation(k);
    if (first_of_kind || rank(o) > rank(kind)) kind = o;
    return true;
  };

  // [dcl.fct.def.default]: a parameter the implicit declaration cannot have deletes the defaulted
  // one.
  const auto mismatched = [&](QualType parameter, bool move) {
    if (!types.is_reference(parameter)) return false;
    const QualType source = types.canonical(types.referee(parameter));
    return sema::Types::is_volatile(source) || (move && sema::Types::is_const(source));
  };
  const auto non_const_copy = [&](QualType parameter, bool move) {
    return !move && class_subobjects && types.is_reference(parameter) &&
           !sema::Types::is_const(types.canonical(types.referee(parameter)));
  };
  const QualType owner = types.class_type(cls);
  for (const auto& member : rec.members) {
    if (member.is_dtor) {
      if (!written(destructor, member, false)) return {};
    } else if (const auto constructor_parameter = copy_move_constructor_parameter(member, owner)) {
      const bool move = types.rec(*constructor_parameter).rvalue_ref;
      if (!written(move ? move_constructor : copy_constructor, member, mismatched(*constructor_parameter, move),
                   non_const_copy(*constructor_parameter, move)))
        return {};
    } else if (const auto assignment = assignment_parameter(member, owner)) {
      const bool move = types.is_reference(*assignment) && types.rec(*assignment).rvalue_ref;
      if (!written(move ? move_assignment : copy_assignment, member,
                   types.rec(member.type).fn_cv != sema::Cv::none || mismatched(*assignment, move),
                   non_const_copy(*assignment, move)))
        return {};
    }
  }

  // Clang 23 counts a kind none of whose declarations has satisfied constraints as nontrivial,
  // where the draft finds no eligible one; GCC 16 follows the draft (docs/compatibility.toml).
  if (clang)
    for (Kind k : {copy_constructor, move_constructor, copy_assignment, move_assignment, destructor})
      if (declared[k] && !satisfied[k]) operation(k) = eligible_nontrivial;
  // Even deleted declarations affect the implicit declaration rules ([class.copy.ctor],
  // [class.copy.assign]).
  const bool declares_move = declared[move_constructor] || declared[move_assignment];
  const bool implicit_move = !declares_move && !declared[copy_constructor] && !declared[copy_assignment] &&
                             !declared[destructor];
  if (!declared[copy_constructor]) facts.copy_constructor = declares_move ? ineligible : implicit.copy_constructor;
  if (!declared[move_constructor]) facts.move_constructor = implicit_move ? implicit.move_constructor : ineligible;
  if (!declared[copy_assignment]) facts.copy_assignment = declares_move ? ineligible : implicit.copy_assignment;
  if (!declared[move_assignment]) facts.move_assignment = implicit_move ? implicit.move_assignment : ineligible;
  if (!declared[destructor]) {
    facts.destructor = implicit.destructor;
    facts.destructor_user_provided = false;  // implicitly declared
  }
  // GCC resolves a written declaration's selections where it declares it: only implicitly
  // declared members keep GCC's own facts (#2079).
  if (at.draft) {
    const sema::TrivialCopyability& d = *at.draft;
    if (declared[copy_constructor]) facts.copy_constructor = d.copy_constructor;
    if (declared[move_constructor]) facts.move_constructor = d.move_constructor;
    if (declared[copy_assignment]) facts.copy_assignment = d.copy_assignment;
    if (declared[move_assignment]) facts.move_assignment = d.move_assignment;
    if (declared[destructor]) facts.destructor = d.destructor;
  }
  // [class.dtor]/7.2: for a union the defaulted destructor also needs a nondeleted trivial
  // constructor selected by default-initialization. Defer selection among written constructors.
  if (rec.union_ && facts.destructor == eligible_trivial &&
      std::ranges::any_of(rec.members, &sema::MemberDeclRec::is_ctor)) return {};
  return facts;
}

}  // namespace ycxx::parse
