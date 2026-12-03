// Module implementation unit for ycxx.parse: the [class.prop] facts of a class's special members.
// Kept out of parse.cppm so routine edits do not regenerate the ycxx.parse BMI.
module ycxx.parse;

import std;
import ycxx.ast;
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

}  // namespace

// What an implicit or defaulted special member of `owner` selects for its subobject of class type
// `declared` (or an array of them), by the facts of that class ([class.copy.ctor]/10–11,
// [class.copy.assign]/7–9, [class.dtor]/7–8): `ineligible` when overload resolution finds a
// deleted or inaccessible function or none, `unknown` where these facts do not establish which
// function it selects. The copies read a const source (a mutable member's is not const), the
// moves an xvalue; a `TrivialCopyability`'s operations stand for the selected functions.
sema::TrivialCopyability Program::subobject_operations(EntityId owner, QualType declared, bool base, bool mutable_) const {
  using enum CopyOperation;
  auto& types = w_->types;
  QualType t = types.canonical(declared);
  while (types.is_array(t)) t = types.canonical(types.add_cv(types.rec(t).inner, sema::Types::cv(t)));
  // No implicit operation takes a volatile class object.
  if (!types.is_class(t) || types.is_dependent(t) || sema::Types::is_volatile(t)) return {};
  const EntityId cls = types.class_of(t);
  const sema::ClassRec* sub = classes_.find(cls);
  if (!sub || !sub->defined || !sub->member_declarations_valid) return {};
  const sema::TrivialCopyability& facts = sub->trivial_copyability;
  const QualType type = types.class_type(cls);
  const bool is_const = sema::Types::is_const(t);

  // Its written copy and move operations, and whether a template could compete with them.
  const sema::MemberDeclRec* copy_ctor = nullptr;
  const sema::MemberDeclRec* move_ctor = nullptr;
  const sema::MemberDeclRec* copy_assign = nullptr;
  const sema::MemberDeclRec* move_assign = nullptr;
  bool ctor_templates = false, assignment_templates = false, qualified_assignment = false;
  for (const sema::MemberDeclRec& m : sub->members) {
    if (!member_decl(m.entity)) continue;  // implicitly declared
    if (m.is_template) {
      ctor_templates |= m.is_ctor;
      assignment_templates |= m.is_function && w_->ins.names.spelling(m.name) == "operator=";
    } else if (const auto p = copy_move_constructor_parameter(m, type)) {
      (types.rec(*p).rvalue_ref ? move_ctor : copy_ctor) = &m;
    } else if (const auto a = assignment_parameter(m, type)) {
      (types.is_reference(*a) && types.rec(*a).rvalue_ref ? move_assign : copy_assign) = &m;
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

  sema::TrivialCopyability selected;
  selected.destructor = accessible(facts.destructor, sub->destructor_declaration());

  // Copy construction from a const lvalue: no template is better than a copy constructor taking
  // a const reference. The implicit one takes `M&` when a subobject's copy needs it ([class.copy.ctor]/7).
  CopyOperation copy = unknown;
  if (copy_ctor) copy = takes_const(*copy_ctor, false) ? accessible(facts.copy_constructor, copy_ctor->entity) : unknown;
  else if (copy_takes_const(*sub, false)) copy = facts.copy_constructor;
  // Without a move constructor, or with a defaulted one defined as deleted, which overload
  // resolution ignores ([class.copy.ctor]/10), the copy constructor moves unless a template is better.
  const CopyOperation copy_moves = ctor_templates ? unknown : copy;
  selected.copy_constructor = mutable_ && ctor_templates ? unknown : copy;
  if (is_const) {
    selected.move_constructor = copy_moves;  // a move constructor binds no const xvalue
  } else if (move_ctor) {
    if (!moves_unqualified(*move_ctor)) selected.move_constructor = unknown;
    else if (move_ctor->is_deleted && move_ctor->defaulted == sema::CopyState::ordinary) selected.move_constructor = ineligible;
    else if (facts.move_constructor == ineligible) selected.move_constructor = copy_moves;
    else selected.move_constructor = accessible(facts.move_constructor, move_ctor->entity);
  } else {
    selected.move_constructor = facts.move_constructor == ineligible ? copy_moves : facts.move_constructor;
  }

  // Assignment to a const object selects no copy or move assignment operator that is not const.
  if (is_const) {
    selected.copy_assignment = selected.move_assignment =
        qualified_assignment || assignment_templates ? unknown : ineligible;
    return selected;
  }
  CopyOperation copy_assignment = unknown;
  if (copy_assign)
    copy_assignment = takes_const(*copy_assign, true) ? accessible(facts.copy_assignment, copy_assign->entity) : unknown;
  else if (copy_takes_const(*sub, true)) copy_assignment = facts.copy_assignment;
  const CopyOperation copy_assignment_moves = assignment_templates ? unknown : copy_assignment;
  selected.copy_assignment = mutable_ && assignment_templates ? unknown : copy_assignment;
  if (move_assign) {
    const auto function = types.rec(move_assign->type);
    if (!moves_unqualified(*move_assign) || function.fn_cv != sema::Cv::none || function.fn_ref == ast::RefQual::rvalue)
      selected.move_assignment = unknown;
    else if (move_assign->is_deleted && !move_assign->explicit_defaulted_assignment) selected.move_assignment = ineligible;
    else if (facts.move_assignment == ineligible) selected.move_assignment = copy_assignment_moves;
    else selected.move_assignment = accessible(facts.move_assignment, move_assign->entity);
  } else {
    selected.move_assignment = facts.move_assignment == ineligible ? copy_assignment_moves : facts.move_assignment;
  }
  return selected;
}

// The special members' facts of the completed class `cls` from its written declarations and, for
// those implicitly declared or defaulted on their first declaration, from its subobjects
// ([class.prop], [special], [class.copy.ctor], [class.copy.assign], [class.dtor]).
sema::TrivialCopyability Program::class_trivial_copyability(EntityId cls, const sema::ClassRec& rec) {
  using enum sema::CopyOperation;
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
    sema::TrivialCopyability selected = subobject_operations(cls, type, base, mutable_);
    if (rec.union_) {
      // The union's destructor is not its variant members' ([class.dtor]/8); one that is not
      // trivial is not supported (#203).
      if (selected.destructor != eligible_trivial) return false;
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
  // A written declaration of kind `k`: deleted, defaulted on its first declaration (the implicit
  // operation, unless its declaration deletes it), or user-provided. A defaulted copy from a
  // non-const reference can select other operations of the subobjects than the implicit one.
  const auto written = [&](Kind k, const sema::MemberDeclRec& member, bool would_delete, bool other_source = false) {
    if (declared[k] || types.is_dependent(member.type)) return false;
    const auto decl = member_decl(member.entity);
    const auto first = decl ? decl_sema(*decl) : std::nullopt;
    if (!first || first->constraint != NodeId::none || first->constraints != ConstId::none) return false;
    declared[k] = true;
    CopyOperation& o = operation(k);
    bool user_provided = false;
    // [dcl.fct.def.default]/5: defaulting after the in-class declaration is user-provided.
    if (member.is_deleted && member.defaulted == sema::CopyState::ordinary && !member.explicit_defaulted_assignment) {
      o = ineligible;
    } else if (defaulted_member_definition(index(decl->item), *first)) {
      o = would_delete ? ineligible : other_source ? unknown : implicit_operation(k);
      // A virtual destructor is not trivial ([class.dtor]/8).
      if (k == destructor && member.is_virtual) combine(o, eligible_nontrivial);
    } else {
      o = eligible_nontrivial;
      user_provided = true;
    }
    if (k == destructor) facts.destructor_user_provided = user_provided;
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
  // [class.dtor]/7.2: for a union the defaulted destructor also needs a nondeleted trivial
  // constructor selected by default-initialization. Defer selection among written constructors.
  if (rec.union_ && facts.destructor == eligible_trivial &&
      std::ranges::any_of(rec.members, &sema::MemberDeclRec::is_ctor)) return {};
  return facts;
}

}  // namespace ycxx::parse
