// Normalize typed C++ declarations and annotations before checking function bodies.
module ycxx.pipeline:policy_registry;

import std;
import ycxx.ast;
import ycxx.diagnostics;
import ycxx.sema;
import :mangle;

namespace ycxx::pipeline {

using ast::EntityId;
using ast::QualType;

enum class Ownership { ordinary, affine, linear };
enum class VariantSide { none, first, second };
// Values match the public C++26 `ycxx::ownership::operation` enumerators.
enum class OwnershipEffect { unknown = 0, issue = 1, observe = 2, consume = 3, transfer = 4, verified_observe = 5 };

bool is_observation(OwnershipEffect effect) {
  return effect == OwnershipEffect::observe || effect == OwnershipEffect::verified_observe;
}

bool ownership_observation_value(const sema::World& world, QualType type) {
  const auto canonical = world.types.canonical(type);
  return !sema::Types::is_volatile(canonical) &&
         (world.types.is_arithmetic(canonical) || world.types.rec(canonical).kind == sema::TypeKind::enum_);
}

struct PolicyAlias {
  EntityId entity;
  bool active;
};

struct PolicySite {
  PolicyAlias declaration;
  ast::Loc at;
  ast::u32 width = 1;
};

struct PolicyAnnotationSite {
  EntityId declaration;
  QualType declaration_type;
  QualType annotation_type;
  ast::ConstId value;
  ast::Loc at;
  ast::u32 width = 1;
};

struct PolicyOrigin {
  ast::u32 unit;
  ast::Loc at;
};

struct PolicyProblemNote {
  std::string text;
  std::optional<PolicyOrigin> origin{};
};

struct PolicyProblem {
  PolicyOrigin origin;
  std::string message;
  std::string code = "policy.invalid_declaration";
  std::string help{};
  std::vector<PolicyProblemNote> notes{};
  ast::u32 width = 1;
  std::string documentation_url{};
};

// An internal-linkage declaration in a shared header can have the same entity handle in
// several inputs. Its policy applies to the function in the input that activated it.
using PolicyOperation = std::pair<EntityId, std::optional<ast::u32>>;

PolicyOperation policy_operation(const sema::World& world, EntityId entity, ast::u32 unit) {
  const auto* declaration = world.entities.find(entity);
  return {entity, declaration && declaration->linkage == ast::Linkage::internal ? std::optional(unit) : std::nullopt};
}

struct EffectBound {
  std::vector<QualType> tags;
  bool trusted;
  std::vector<std::pair<QualType, ast::u64>> grades;
  bool operator==(const EffectBound&) const = default;
};

std::string effect_name(const sema::World& world, QualType tag) {
  const auto entity = world.types.rec(tag).entity;
  bool specialized = false;
  std::string name;
  for (auto scope = entity; scope != EntityId::none;) {
    const auto* part = world.entities.find(scope);
    if (!part) break;
    const auto component = world.ins.names.spelling(part->name);
    if (!component.empty()) {
      const bool specialization = part->templ != EntityId::none;
      specialized |= specialization;
      const auto spelling = specialization ? std::format("{}<…>", component) : std::string(component);
      name = name.empty() ? spelling : std::format("{}::{}", spelling, name);
    }
    scope = part->scope;
  }
  if (name.empty()) return world.types.spell(tag);
  if (!specialized) return name;

  const auto encoding = mangled_type(world.ins, tag, [&](EntityId id) {
    const auto& part = world.entities.rec(id);
    return ClassName{std::string(world.ins.names.spelling(part.name)), part.scope, part.templ, part.args,
                     part.kind == sema::EntityKind::class_ || part.kind == sema::EntityKind::class_template};
  }, ast::Compatibility::spec, world.target);
  if (encoding)
    if (auto decoded = diagnostics::demangle_cxx_type(*encoding)) return std::move(*decoded);
  return name;
}

struct PolicyDeclarations {
  std::vector<std::tuple<QualType, Ownership, PolicyOrigin>> resources;
  std::vector<std::pair<QualType, PolicyOrigin>> move_transfers;
  std::vector<std::tuple<PolicyOperation, OwnershipEffect, PolicyOrigin>> operations;
  std::vector<std::tuple<PolicyOperation, EffectBound, PolicyOrigin>> effect_bounds;
  std::vector<std::pair<QualType, PolicyOrigin>> variants;
  std::vector<PolicyProblem> problems;
};

struct TrackedVariant {
  QualType type;
  QualType first;
  QualType second;
  Ownership first_ownership;
  Ownership second_ownership;
};

struct OwnershipPolicy {
  std::vector<std::pair<QualType, Ownership>> resources;
  std::vector<QualType> move_transfers;
  std::vector<std::pair<PolicyOperation, OwnershipEffect>> operations;
  std::vector<PolicyOperation> observer_definitions;
  std::vector<PolicyOperation> labeled_observers;
  std::vector<TrackedVariant> variants;
  std::vector<std::pair<QualType, QualType>> variant_storage_types;
  std::vector<QualType> variant_member_types;

  bool has_observer_definition(PolicyOperation operation) const {
    return std::ranges::binary_search(observer_definitions, operation);
  }

  Ownership ownership(QualType canonical) const {
    const auto type = ast::without_cv(canonical);
    const auto it = std::ranges::lower_bound(resources, type, std::ranges::less{}, &decltype(resources)::value_type::first);
    return it != resources.end() && it->first == type ? it->second : Ownership::ordinary;
  }

  bool transfers_on_move(QualType canonical) const {
    return std::ranges::binary_search(move_transfers, canonical);
  }

  OwnershipEffect effect(PolicyOperation operation) const {
    const auto it = std::ranges::lower_bound(operations, operation, std::ranges::less{}, &decltype(operations)::value_type::first);
    return it != operations.end() && it->first == operation ? it->second : OwnershipEffect::unknown;
  }

  const TrackedVariant* variant(QualType canonical) const {
    const auto type = ast::without_cv(canonical);
    const auto it = std::ranges::lower_bound(variants, type, std::ranges::less{}, &TrackedVariant::type);
    return it != variants.end() && it->type == type ? &*it : nullptr;
  }
};

struct PolicyRegistry {
  OwnershipPolicy ownership;
  std::map<PolicyOperation, EffectBound> effects;
  std::map<PolicyOperation, PolicyOrigin> effect_origins;
  std::set<PolicyOperation> external_effect_declarations;
  std::map<ast::u32, std::vector<PolicyProblem>> problems;
};

namespace {

enum class Marker {
  other, policy, use_policy, affine, linear, move_transfers, creates, observes, verified_observes, consumes, transfers,
  variant, tracks_variant, variant_storage, variant_member_cleanup,
  effect_set, effect_grade, effect_bound, trusted_effect_bound, effect_contract, trusted_effect_contract,
  scoped_handler, capability_token, runtime_state,
};

struct Specialization {
  Marker marker = Marker::other;
  const sema::EntityRec* entity = nullptr;
};

bool in_policy_namespace(const sema::World& world, EntityId scope, std::string_view name) {
  const auto* inner = world.entities.find(scope);
  if (!inner || inner->kind != sema::EntityKind::namespace_ || world.ins.names.spelling(inner->name) != name) return false;
  const auto* outer = world.entities.find(inner->scope);
  return outer && outer->kind == sema::EntityKind::namespace_ && outer->scope == EntityId::none &&
         world.ins.names.spelling(outer->name) == "ycxx";
}

Specialization marker(const sema::World& world, EntityId id) {
  const auto* specialized = world.entities.find(id);
  if (!specialized || specialized->kind != sema::EntityKind::class_) return {};
  const auto* primary = world.entities.find(specialized->templ);
  if (!primary || primary->kind != sema::EntityKind::class_template) return {};
  const auto name = world.ins.names.spelling(primary->name);
  if (name == "token" && in_policy_namespace(world, primary->scope, "capabilities"))
    return {Marker::capability_token, specialized};
  if (in_policy_namespace(world, primary->scope, "effects")) {
    if (name == "scoped_handler") return {Marker::scoped_handler, specialized};
    if (name == "set") return {Marker::effect_set, specialized};
    if (name == "at_most") return {Marker::effect_grade, specialized};
    if (name == "bound") return {Marker::effect_bound, specialized};
    if (name == "trusted") return {Marker::trusted_effect_bound, specialized};
    if (name == "contract") return {Marker::effect_contract, specialized};
    if (name == "trusted_contract") return {Marker::trusted_effect_contract, specialized};
    return {};
  }
  const auto* scope = world.entities.find(primary->scope);
  if (scope && scope->kind == sema::EntityKind::namespace_ && world.ins.names.spelling(scope->name) == "detail" &&
      in_policy_namespace(world, scope->scope, "ownership")) {
    if (name == "variant_storage") return {Marker::variant_storage, specialized};
    if (name == "variant_member_cleanup") return {Marker::variant_member_cleanup, specialized};
  }
  if (!in_policy_namespace(world, primary->scope, "ownership")) return {};
  if (name == "policy") return {Marker::policy, specialized};
  if (name == "use_policy") return {Marker::use_policy, specialized};
  if (name == "affine") return {Marker::affine, specialized};
  if (name == "linear") return {Marker::linear, specialized};
  if (name == "move_transfers") return {Marker::move_transfers, specialized};
  if (name == "variant") return {Marker::variant, specialized};
  if (name == "tracks_variant") return {Marker::tracks_variant, specialized};
  if (name == "creates") return {Marker::creates, specialized};
  if (name == "observes") return {Marker::observes, specialized};
  if (name == "verified_observes") return {Marker::verified_observes, specialized};
  if (name == "consumes") return {Marker::consumes, specialized};
  if (name == "transfers") return {Marker::transfers, specialized};
  if (name == "runtime_state") return {Marker::runtime_state, specialized};
  return {};
}

EntityId class_entity(const sema::World& world, QualType type) {
  return world.types.is_class(type) ? world.types.class_of(type) : EntityId::none;
}

std::optional<EntityId> function_address(const ast::Interners& in, ast::ConstId value) {
  if (in.values.is<ast::VLvalue>(value)) {
    const auto address = in.values.get<ast::VLvalue>(value);
    if (address.offset != 0 || in.seqs.size(address.path) != 0) return std::nullopt;
    value = address.base;
  }
  if (!in.values.is<ast::VEntity>(value)) return std::nullopt;
  return in.values.get<ast::VEntity>(value).entity;
}

OwnershipEffect effect_of(Marker item) {
  switch (item) {
  case Marker::creates: return OwnershipEffect::issue;
  case Marker::observes: return OwnershipEffect::observe;
  case Marker::verified_observes: return OwnershipEffect::verified_observe;
  case Marker::consumes: return OwnershipEffect::consume;
  case Marker::transfers: return OwnershipEffect::transfer;
  default: return OwnershipEffect::unknown;
  }
}

enum class AnnotationKind { other, resource, operation, move_constructor };

AnnotationKind annotation_kind(const sema::World& world, QualType type) {
  const auto t = world.types.rec(type);
  if (t.kind != sema::TypeKind::enum_) return AnnotationKind::other;
  const auto* entity = world.entities.find(t.entity);
  if (!entity || !in_policy_namespace(world, entity->scope, "ownership")) return AnnotationKind::other;
  const auto name = world.ins.names.spelling(entity->name);
  if (name == "resource_mode") return AnnotationKind::resource;
  if (name == "operation") return AnnotationKind::operation;
  if (name == "move_constructor") return AnnotationKind::move_constructor;
  return AnnotationKind::other;
}

struct EffectLimitConflict {
  QualType tag;
  std::optional<ast::u64> first;
  std::optional<ast::u64> second;
};

using EffectBoundError = std::variant<std::string_view, EffectLimitConflict>;

std::expected<EffectBound, EffectBoundError> read_effect_bound(const sema::World& world, const ast::TemplateArg& arg,
                                                             bool trusted) {
  const auto bad_set = std::unexpected(EffectBoundError{std::string_view(
      "effect bound requires ycxx::effects::set of unqualified class or enum tags or at_most grades")});
  if (arg.kind != ast::TemplateArgKind::type) return bad_set;
  const auto [kind, declaration] = marker(world, class_entity(world, arg.type));
  if (kind != Marker::effect_set || declaration->args.size() != 1 ||
      declaration->args.front().kind != ast::TemplateArgKind::pack)
    return bad_set;

  std::vector<std::pair<QualType, std::optional<ast::u64>>> entries;
  for (const auto& tag : world.ins.seqs.elements(declaration->args.front().elems)) {
    if (tag.kind != ast::TemplateArgKind::type) return bad_set;
    auto type = world.types.canonical(tag.type);
    std::optional<ast::u64> maximum;
    const auto [entry, grade] = marker(world, class_entity(world, type));
    if (entry == Marker::effect_grade) {
      if (ast::cv_of(type) != ast::Cv::none || grade->args.size() != 2 ||
          grade->args[0].kind != ast::TemplateArgKind::type || grade->args[1].kind != ast::TemplateArgKind::value ||
          !world.ins.values.is<ast::VInt>(grade->args[1].value))
        return bad_set;
      const auto bits = ast::int_bits(world.ins, grade->args[1].value);
      if (bits.hi != 0 || bits.lo == 0) return bad_set;
      maximum = bits.lo;
      type = world.types.canonical(grade->args[0].type);
      if (marker(world, class_entity(world, type)).marker == Marker::effect_grade)
        return bad_set;
    }
    const auto kind = world.types.rec(type).kind;
    if (ast::cv_of(type) != ast::Cv::none || (kind != sema::TypeKind::class_ && kind != sema::TypeKind::enum_))
      return bad_set;
    entries.emplace_back(type, maximum);
  }
  std::ranges::sort(entries);
  EffectBound out{{}, trusted, {}};
  out.tags.reserve(entries.size());
  std::optional<ast::u64> previous;
  for (const auto& [tag, maximum] : entries) {
    if (!out.tags.empty() && out.tags.back() == tag) {
      if (maximum != previous)
        return std::unexpected(EffectBoundError{EffectLimitConflict{tag, previous, maximum}});
      continue;
    }
    previous = maximum;
    out.tags.push_back(tag);
    if (maximum) out.grades.emplace_back(tag, *maximum);
  }
  return out;
}

bool namespace_function(const sema::World& world, const sema::EntityRec* entity) {
  if (!entity || entity->kind != sema::EntityKind::function) return false;
  if (entity->scope == EntityId::none) return true;
  const auto* scope = world.entities.find(entity->scope);
  return scope && scope->kind == sema::EntityKind::namespace_;
}

bool effect_signature(const sema::World& world, EntityId id) {
  const auto* entity = world.entities.find(id);
  if (!namespace_function(world, entity)) return false;
  const auto fn = world.types.rec(entity->type);
  const auto scalar_or_reference = [&](QualType type) {
    const auto kind = world.types.rec(type).kind;
    return kind == sema::TypeKind::reference || world.types.is_scalar(type);
  };
  return fn.kind == sema::TypeKind::function && !fn.variadic &&
         (world.types.is_void(fn.inner) || scalar_or_reference(fn.inner)) &&
         std::ranges::all_of(fn.params, scalar_or_reference);
}

bool compatible(const sema::World& world, const OwnershipPolicy& policy, EntityId id, OwnershipEffect effect) {
  const auto* entity = world.entities.find(id);
  if (!namespace_function(world, entity)) return false;
  const auto fn = world.types.rec(entity->type);
  if (fn.kind != sema::TypeKind::function || !fn.fn_noexcept || fn.variadic) return false;
  const auto result = world.types.canonical(fn.inner);
  if (effect == OwnershipEffect::issue)
    return fn.params.empty() && ast::cv_of(result) == ast::Cv::none && policy.ownership(result) != Ownership::ordinary;
  if (fn.params.size() != 1) return false;
  const auto arg = world.types.rec(fn.params.front());
  if (arg.kind != sema::TypeKind::reference) return false;
  const auto resource = world.types.canonical(arg.inner);
  if (policy.ownership(resource) == Ownership::ordinary) return false;
  if (is_observation(effect))
    return !arg.rvalue_ref && ast::cv_of(resource) == ast::Cv::const_ &&
           (world.types.is_void(result) || ownership_observation_value(world, result));
  if (!arg.rvalue_ref || ast::cv_of(resource) != ast::Cv::none) return false;
  return effect == OwnershipEffect::transfer ? result == resource : world.types.is_void(result);
}

std::string_view ownership_mode(Ownership mode) {
  return mode == Ownership::linear ? "linear" : "affine";
}

std::string ownership_obligation(Ownership mode) {
  return mode == Ownership::linear ? "a linear owner must be consumed or transfer its obligation before leaving scope"
                                   : "an affine value may be dropped unused or consumed at most once";
}

std::string_view operation_contract(OwnershipEffect effect) {
  switch (effect) {
  case OwnershipEffect::issue: return "creates";
  case OwnershipEffect::observe: return "observes";
  case OwnershipEffect::verified_observe: return "verified_observes";
  case OwnershipEffect::consume: return "consumes";
  case OwnershipEffect::transfer: return "transfers";
  case OwnershipEffect::unknown: return "unknown";
  }
  std::unreachable();
}

std::string_view operation_requirement(OwnershipEffect effect) {
  switch (effect) {
  case OwnershipEffect::issue: return "return an unqualified registered resource by value and take no arguments";
  case OwnershipEffect::observe:
  case OwnershipEffect::verified_observe:
    return "take one registered resource by const, non-volatile lvalue reference and return void or a non-volatile arithmetic or enum value";
  case OwnershipEffect::consume: return "take one unqualified registered resource by rvalue reference and return void";
  case OwnershipEffect::transfer: return "take one unqualified registered resource by rvalue reference and return that resource type";
  case OwnershipEffect::unknown: return "declare a recognized ownership operation";
  }
  std::unreachable();
}

std::string_view function_name(const sema::World& world, EntityId id) {
  if (const auto* entity = world.entities.find(id)) return world.ins.names.spelling(entity->name);
  return "<unknown declaration>";
}

std::string function_type(const sema::World& world, EntityId id) {
  if (const auto* entity = world.entities.find(id)) return world.types.spell(entity->type);
  return "<unknown type>";
}

std::string effect_allowance(const EffectBound& bound, QualType tag) {
  if (!std::ranges::binary_search(bound.tags, tag)) return "allows no uses";
  const auto grade = std::ranges::lower_bound(bound.grades, tag, {}, &std::pair<QualType, ast::u64>::first);
  if (grade == bound.grades.end() || grade->first != tag) return "allows unlimited uses";
  return std::format("allows at most {} {}", grade->second, grade->second == 1 ? "use" : "uses");
}

std::vector<PolicyProblemNote> effect_conflict_notes(const sema::World& world, const EffectBound& bound,
                                                    const EffectBound& previous, PolicyOrigin earlier) {
  std::string current_text = bound.trusted ? "this declaration trusts the bound" : "this declaration requires verification";
  std::string earlier_text = previous.trusted ? "previous declaration trusts the bound" : "previous declaration requires verification";
  std::vector<QualType> tags;
  std::ranges::set_union(bound.tags, previous.tags, std::back_inserter(tags));
  std::vector<std::tuple<std::string, std::string, std::string>> differences;
  for (const auto tag : tags) {
    auto here = effect_allowance(bound, tag);
    auto there = effect_allowance(previous, tag);
    if (here != there) differences.emplace_back(effect_name(world, tag), std::move(here), std::move(there));
  }
  if (!differences.empty()) {
    std::ranges::sort(differences);
    const auto& [tag, here, there] = differences.front();
    current_text += std::format(" and {} for effect '{}'", here, tag);
    earlier_text += std::format(" and {} for effect '{}'", there, tag);
    if (const auto omitted = differences.size() - 1; omitted != 0)
      current_text += std::format(" ({} other effect {} omitted)", omitted, omitted == 1 ? "difference" : "differences");
  }
  return {{std::move(current_text)}, {std::move(earlier_text), earlier}};
}

}  // namespace

// Interned nominal names may identify two declarations from separate compilations of the same
// source path. Only identities independent of a translation unit can enter an object contract.
class EffectTagIdentity {
public:
  explicit EffectTagIdentity(const sema::World& world) : world_(world) {}

  bool stable(QualType type) {
    const auto record = world_.types.rec(type);
    switch (record.kind) {
    case sema::TypeKind::builtin: return record.builtin != ast::Builtin::dependent;
    case sema::TypeKind::class_:
    case sema::TypeKind::enum_: return entity(record.entity);
    case sema::TypeKind::pointer:
    case sema::TypeKind::reference: return stable(record.inner);
    case sema::TypeKind::array:
      return (record.bound_value == ast::ConstId::none || world_.ins.values.is<ast::VInt>(record.bound_value)) &&
             stable(record.inner);
    case sema::TypeKind::member_pointer: return stable(record.member_owner) && stable(record.inner);
    case sema::TypeKind::function:
      return stable(record.inner) && std::ranges::all_of(record.params, [&](QualType parameter) {
        return stable(parameter);
      });
    default: return false;
    }
  }

private:
  bool entity(EntityId id) {
    if (id == EntityId::none) return false;
    auto [known, fresh] = entities_.try_emplace(id, false);
    if (!fresh) return known->second;
    const auto* record = world_.entities.find(id);
    if (!record || record->linkage != ast::Linkage::external) return false;
    const auto name = world_.ins.names.spelling(record->name);
    // An unnamed namespace is spelled `(anonymous)` in the entity table, even though its
    // identity includes the current primary source's name.
    if (record->kind == sema::EntityKind::namespace_ && name == "(anonymous)") return false;
    if (name.empty() && !record->enum_linkage_name) return false;
    if (record->scope != EntityId::none) {
      const auto* scope = world_.entities.find(record->scope);
      if (!scope || (scope->kind != sema::EntityKind::namespace_ && scope->kind != sema::EntityKind::class_ &&
                     scope->kind != sema::EntityKind::class_template) || !entity(record->scope)) return false;
    }
    if (record->templ != EntityId::none && !entity(record->templ)) return false;
    known->second = std::ranges::all_of(record->args, [&](const ast::TemplateArg& arg) { return argument(arg); });
    return known->second;
  }

  bool argument(const ast::TemplateArg& arg) {
    switch (arg.kind) {
    case ast::TemplateArgKind::type: return stable(arg.type);
    case ast::TemplateArgKind::value: return stable(arg.type) && value(arg.value);
    case ast::TemplateArgKind::template_: return entity(arg.templ);
    case ast::TemplateArgKind::pack:
      return std::ranges::all_of(world_.ins.seqs.elements(arg.elems), [&](const ast::TemplateArg& element) {
        return argument(element);
      });
    }
    return false;
  }

  bool value(ast::ConstId id) {
    const auto& values = world_.ins.values;
    if (values.is<ast::VInt>(id)) return stable(values.get<ast::VInt>(id).type);
    if (values.is<ast::VFloat>(id)) return stable(values.get<ast::VFloat>(id).type);
    if (values.is<ast::VNullptr>(id)) return true;
    if (values.is<ast::VMemberPtr>(id)) return stable(values.get<ast::VMemberPtr>(id).type);
    if (values.is<ast::VAggregate>(id)) {
      const auto aggregate = values.get<ast::VAggregate>(id);
      return stable(aggregate.type) && std::ranges::all_of(world_.ins.seqs.elements(aggregate.elems),
                                                          [&](ast::ConstId element) { return value(element); });
    }
    const auto address = function_address(world_.ins, id);
    if (!address || !entity(*address)) return false;
    const auto& referent = world_.entities.rec(*address);
    return referent.kind == sema::EntityKind::variable ||
           (referent.kind == sema::EntityKind::function && stable(referent.type));
  }

  const sema::World& world_;
  std::map<EntityId, bool> entities_;
};

EntityId capability_token_issuer(const sema::World& world, QualType type) {
  const auto [kind, token] = marker(world, class_entity(world, type));
  if (kind != Marker::capability_token || token->args.size() != 2 ||
      token->args[0].kind != ast::TemplateArgKind::type || token->args[1].kind != ast::TemplateArgKind::value ||
      !world.types.is(token->args[1].type, ast::Builtin::unsigned_long_long))
    return EntityId::none;
  return class_entity(world, token->args[0].type);
}

bool is_affine_runtime_state(const sema::World& world, QualType type) {
  const auto [kind, guard] = marker(world, class_entity(world, type));
  if (kind != Marker::runtime_state || guard->args.size() != 1 ||
      guard->args.front().kind != ast::TemplateArgKind::value ||
      !world.types.is(guard->args.front().type, ast::Builtin::bool_) ||
      !world.ins.values.is<ast::VInt>(guard->args.front().value))
    return false;
  const auto value = ast::int_bits(world.ins, guard->args.front().value);
  return value.lo == 0 && value.hi == 0;
}

std::optional<std::pair<QualType, QualType>> variant_alternatives(const sema::World& world, QualType type) {
  const auto [kind, variant] = marker(world, class_entity(world, type));
  if (kind != Marker::variant || variant->args.size() != 2 ||
      variant->args[0].kind != ast::TemplateArgKind::type || variant->args[1].kind != ast::TemplateArgKind::type)
    return std::nullopt;
  return std::pair{world.types.canonical(variant->args[0].type), world.types.canonical(variant->args[1].type)};
}

VariantSide variant_tag(const sema::World& world, QualType type) {
  const auto* tag = world.entities.find(class_entity(world, type));
  if (!tag || !in_policy_namespace(world, tag->scope, "ownership")) return VariantSide::none;
  const auto name = world.ins.names.spelling(tag->name);
  if (name == "first_t") return VariantSide::first;
  if (name == "second_t") return VariantSide::second;
  return VariantSide::none;
}

bool tracked_variant_helper(const sema::World& world, const OwnershipPolicy& policy, QualType type) {
  if (policy.variants.empty()) return false;
  const auto [kind, helper] = marker(world, class_entity(world, type));
  if (kind != Marker::variant_storage && kind != Marker::variant_member_cleanup) return false;
  const std::size_t arity = kind == Marker::variant_storage ? 2 : 1;
  if (helper->args.size() != arity || std::ranges::any_of(helper->args, [](const auto& argument) {
        return argument.kind != ast::TemplateArgKind::type;
      }))
    return false;
  const auto first = world.types.canonical(helper->args[0].type);
  if (kind == Marker::variant_member_cleanup)
    return std::ranges::binary_search(policy.variant_member_types, first);
  return std::ranges::binary_search(policy.variant_storage_types,
                                    std::pair{first, world.types.canonical(helper->args[1].type)});
}

const sema::EntityRec* scoped_effect_handler(const sema::World& world, QualType type) {
  const auto specialization = marker(world, class_entity(world, type));
  return specialization.marker == Marker::scoped_handler ? specialization.entity : nullptr;
}

std::optional<PolicyAlias> policy_alias(const sema::World& world, QualType type) {
  const auto entity = class_entity(world, type);
  const auto kind = marker(world, entity).marker;
  if (kind == Marker::policy || kind == Marker::use_policy) return PolicyAlias{entity, kind == Marker::use_policy};
  return std::nullopt;
}

bool is_policy_annotation(const sema::World& world, QualType type) {
  const auto kind = marker(world, class_entity(world, type)).marker;
  return kind == Marker::effect_contract || kind == Marker::trusted_effect_contract ||
         annotation_kind(world, type) != AnnotationKind::other;
}

PolicyDeclarations read_policy_declarations(const sema::World& world, ast::u32 unit,
                                            std::span<const PolicySite> sites,
                                            std::span<const PolicyAnnotationSite> annotations) {
  PolicyDeclarations out;
  std::map<EntityId, const PolicySite*> definitions;
  std::set<EntityId> seen;
  std::vector<std::pair<EntityId, const PolicySite*>> pending;
  for (const auto& site : sites) definitions.try_emplace(site.declaration.entity, &site);
  for (const auto& site : std::views::reverse(sites))
    if (site.declaration.active) pending.emplace_back(site.declaration.entity, &site);
  auto report = [&](ast::Loc at, std::string message) {
    out.problems.push_back({{unit, at}, std::move(message)});
  };
  auto report_annotation = [&](const PolicyAnnotationSite& annotation, std::string message,
                               std::string code, std::string help) {
    auto at = annotation.at;
    auto width = annotation.width;
    if (width > 1) {
      ++at.offset;
      --width;
    }
    out.problems.push_back({.origin = {unit, at}, .message = std::move(message), .code = std::move(code),
                            .help = std::move(help), .width = width,
                            .documentation_url = "https://ycxx.org/guides/editors/#declare-ownership-with-annotations"});
  };
  auto resource = [&](QualType type, Ownership mode, ast::Loc at) {
    out.resources.emplace_back(type, mode, PolicyOrigin{unit, at});
  };
  auto operation = [&](EntityId entity, OwnershipEffect effect, ast::Loc at) {
    out.operations.emplace_back(policy_operation(world, entity, unit), effect, PolicyOrigin{unit, at});
  };
  auto effect_bound = [&](EntityId entity, const ast::TemplateArg& arg, bool trusted, ast::Loc at,
                          ast::u32 width = 1) {
    auto bound = read_effect_bound(world, arg, trusted);
    if (bound) {
      out.effect_bounds.emplace_back(policy_operation(world, entity, unit), std::move(*bound),
                                     PolicyOrigin{unit, at});
      return;
    }
    const auto* conflict = std::get_if<EffectLimitConflict>(&bound.error());
    if (!conflict) {
      report(at, std::string(std::get<std::string_view>(bound.error())));
      return;
    }
    if (width > 1) {
      ++at.offset;
      --width;
    }
    const auto describe_limit = [](std::optional<ast::u64> count) {
      if (!count) return std::string("unlimited uses per call");
      return std::format("at most {} use{} per call", *count, *count == 1 ? "" : "s");
    };
    out.problems.push_back({.origin = {unit, at},
                            .message = std::format("effect set gives '{}' conflicting per-call limits", effect_name(world, conflict->tag)),
                            .code = "policy.effect_limit_conflict", .help = "keep one entry for this effect with the intended limit",
                            .notes = {{std::format("one entry allows {} and another allows {}", describe_limit(conflict->first),
                                                   describe_limit(conflict->second))}},
                            .width = width, .documentation_url = "https://ycxx.org/guides/editors/#declare-per-call-effect-limits"});
  };
  for (const auto& annotation : annotations) {
    const auto [effect_marker, declaration] = marker(world, class_entity(world, annotation.annotation_type));
    if (effect_marker == Marker::effect_contract || effect_marker == Marker::trusted_effect_contract) {
      if (declaration->args.size() == 1)
        effect_bound(annotation.declaration, declaration->args.front(),
                     effect_marker == Marker::trusted_effect_contract, annotation.at, annotation.width);
      else report(annotation.at, "invalid effect contract annotation");
      continue;
    }
    const auto kind = annotation_kind(world, annotation.annotation_type);
    if (!world.ins.values.is<ast::VInt>(annotation.value)) {
      report(annotation.at, "ownership annotation requires an enum constant");
      continue;
    }
    const auto value = ast::int_bits(world.ins, annotation.value);
    if (kind == AnnotationKind::resource || kind == AnnotationKind::move_constructor) {
      const auto type = world.types.canonical(annotation.declaration_type);
      if (class_entity(world, type) != annotation.declaration) {
        if (kind == AnnotationKind::resource)
          report_annotation(annotation, "an ownership resource annotation applies to a class declaration",
                            "policy.ownership_resource_placement",
                            "attach 'resource_mode::affine' or 'resource_mode::linear' to the class that owns the resource");
        else
          report_annotation(annotation, "a move-transfer annotation applies to a class declaration",
                            "policy.ownership_move_placement",
                            "attach 'move_constructor::transfers' to the affine or linear class whose move constructor transfers ownership");
      } else if (kind == AnnotationKind::move_constructor) {
        if (value.hi != 0 || value.lo != 1)
          report_annotation(annotation, "unsupported value for a move-constructor annotation",
                            "policy.ownership_move_value",
                            "use 'move_constructor::transfers' on an affine or linear class whose move constructor transfers ownership");
        else out.move_transfers.emplace_back(type, PolicyOrigin{unit, annotation.at});
      } else if (value.hi != 0 || (value.lo != 1 && value.lo != 2)) {
        report_annotation(annotation, "unsupported value for an ownership resource annotation",
                          "policy.ownership_resource_value",
                          "use 'resource_mode::affine' for at-most-once consumption or 'resource_mode::linear' "
                          "when every checked path must consume or transfer the resource");
      } else resource(type, value.lo == 1 ? Ownership::affine : Ownership::linear, annotation.at);
    } else if (kind == AnnotationKind::operation) {
      if (value.hi != 0 || value.lo < 1 || value.lo > static_cast<ast::u64>(OwnershipEffect::verified_observe)) {
        report_annotation(annotation, "unsupported value for an ownership operation annotation",
                          "policy.ownership_operation_value",
                          "use a named 'operation' value such as 'operation::observes', matching how the function handles the resource");
      } else operation(annotation.declaration, static_cast<OwnershipEffect>(value.lo), annotation.at);
    }
  }
  while (!pending.empty()) {
    auto [id, site] = pending.back();
    pending.pop_back();
    if (auto origin = definitions.find(id); origin != definitions.end()) site = origin->second;
    const auto at = site->at;
    const auto [kind, decl] = marker(world, id);
    if (kind == Marker::other) {
      report(at, "unrecognized entry in ownership policy");
      continue;
    }
    if (!seen.insert(id).second) continue;
    const auto& args = decl->args;
    if (kind == Marker::policy || kind == Marker::use_policy) {
      if (args.size() != 1 || args.front().kind != ast::TemplateArgKind::pack) {
        report(at, "an ownership policy requires a pack of entries");
        continue;
      }
      const auto entries = world.ins.seqs.elements(args.front().elems);
      for (const auto& entry : std::views::reverse(entries))
        pending.emplace_back(entry.kind == ast::TemplateArgKind::type ? class_entity(world, entry.type) : EntityId::none, site);
      continue;
    }
    if (kind == Marker::affine || kind == Marker::linear || kind == Marker::move_transfers) {
      if (args.size() != 1 || args.front().kind != ast::TemplateArgKind::type || !world.types.is_class(args.front().type) ||
          ast::cv_of(world.types.canonical(args.front().type)) != ast::Cv::none) {
        report(at, kind == Marker::move_transfers ? "a move-transfer contract must name an unqualified class type"
                                                  : "an ownership resource must name an unqualified class type");
        continue;
      }
      const auto type = world.types.canonical(args.front().type);
      if (kind == Marker::move_transfers) out.move_transfers.emplace_back(type, PolicyOrigin{unit, at});
      else resource(type, kind == Marker::linear ? Ownership::linear : Ownership::affine, at);
      continue;
    }
    if (kind == Marker::tracks_variant) {
      if (args.size() != 1 || args.front().kind != ast::TemplateArgKind::type) {
        report(at, "a tracked variant must name an unqualified ycxx::ownership::variant specialization");
        continue;
      }
      const auto type = world.types.canonical(args.front().type);
      if (ast::cv_of(type) != ast::Cv::none || !variant_alternatives(world, type)) {
        report(at, "a tracked variant must name an unqualified ycxx::ownership::variant specialization");
        continue;
      }
      out.variants.emplace_back(type, PolicyOrigin{unit, at});
      continue;
    }
    if (kind == Marker::effect_bound || kind == Marker::trusted_effect_bound) {
      const auto function = args.size() == 3 && args[1].kind == ast::TemplateArgKind::value
                                ? function_address(world.ins, args[1].value) : std::nullopt;
      if (function) effect_bound(*function, args[2], kind == Marker::trusted_effect_bound, at, site->width);
      else report(at, "an effect bound must name a function by address");
      continue;
    }
    if (effect_of(kind) == OwnershipEffect::unknown) {
      report(at, "unrecognized entry in policy");
      continue;
    }
    const auto function = args.size() == 2 && args[1].kind == ast::TemplateArgKind::value
                              ? function_address(world.ins, args[1].value) : std::nullopt;
    if (!function) {
      report(at, "an ownership operation must name a function by address");
      continue;
    }
    operation(*function, effect_of(kind), at);
  }
  return out;
}

PolicyRegistry compose_policy_registry(const sema::World& world,
                                       std::span<const std::reference_wrapper<const PolicyDeclarations>> fragments) {
  PolicyRegistry out;
  std::map<QualType, std::pair<Ownership, PolicyOrigin>> resources;
  std::map<QualType, PolicyOrigin> move_transfers;
  std::map<PolicyOperation, std::pair<OwnershipEffect, PolicyOrigin>> operations;
  std::map<QualType, PolicyOrigin> variants;
  auto report = [&](PolicyProblem problem) {
    out.problems[problem.origin.unit].push_back(std::move(problem));
  };
  for (const PolicyDeclarations& fragment : fragments) {
    for (const auto& problem : fragment.problems) out.problems[problem.origin.unit].push_back(problem);
    for (const auto& [type, mode, origin] : fragment.resources) {
      const auto [it, fresh] = resources.try_emplace(type, mode, origin);
      if (!fresh && it->second.first != mode) {
        const auto& [earlier, at] = it->second;
        report({origin, std::format("conflicting ownership policies for '{}': declared {} and {}",
                                    world.types.spell(type), ownership_mode(mode), ownership_mode(earlier)),
                "policy.ownership_conflict", "activate only one ownership mode for this type across both declarations",
                {{ownership_obligation(earlier), at}, {ownership_obligation(mode)}}});
      }
    }
    for (const auto& [type, origin] : fragment.move_transfers) move_transfers.try_emplace(type, origin);
    for (const auto& [operation, effect, origin] : fragment.operations) {
      const auto [it, fresh] = operations.try_emplace(operation, effect, origin);
      if (fresh || it->second.first == effect) continue;
      if (is_observation(it->second.first) && is_observation(effect)) {
        if (effect == OwnershipEffect::verified_observe) it->second = {effect, origin};
      } else {
        const auto& [earlier, at] = it->second;
        report({origin, std::format("conflicting contracts for an ownership operation '{}': declared '{}' and '{}'",
                                    function_name(world, operation.first), operation_contract(effect), operation_contract(earlier)),
                "policy.operation_conflict", "choose the contract that describes this function and use it in both declarations",
                {{std::format("'{}' requires the function to {}", operation_contract(earlier), operation_requirement(earlier)), at},
                 {std::format("'{}' requires the function to {}", operation_contract(effect), operation_requirement(effect))}}});
      }
    }
    for (const auto& [type, origin] : fragment.variants)
      variants.try_emplace(type, origin);
    for (const auto& [operation, bound, origin] : fragment.effect_bounds) {
      const auto [it, fresh] = out.effects.try_emplace(operation, bound);
      if (fresh) out.effect_origins.emplace(operation, origin);
      else if (it->second != bound)
        report({origin, std::format("conflicting effect bounds for a function '{}'", function_name(world, operation.first)),
                "policy.effect_bound_conflict", "make the allowed effects, use limits, and verification mode agree across declarations",
                effect_conflict_notes(world, bound, it->second, out.effect_origins.at(operation))});
    }
  }
  for (const auto& [operation, origin] : out.effect_origins)
    if (!effect_signature(world, operation.first))
      report({origin, std::format("effect bound requires a non-variadic namespace function with scalar or reference parameters "
                                 "and a scalar, reference, or void result. '{}' has type '{}'",
                                 function_name(world, operation.first), function_type(world, operation.first)),
              "policy.effect_signature", "attach the effect bound to a function with this signature shape"});
  for (const auto& [type, spec] : resources) out.ownership.resources.emplace_back(type, spec.first);
  for (const auto& [type, origin] : move_transfers) {
    if (resources.contains(type)) out.ownership.move_transfers.push_back(type);
    else report({origin, std::format("a move-transfer contract for '{}' requires an affine or linear resource declaration",
                                     world.types.spell(type)),
                 "policy.move_resource", "activate an affine or linear declaration for this type alongside its move-transfer contract"});
  }
  for (const auto& [type, origin] : variants) {
    const auto [first, second] = *variant_alternatives(world, type);
    const auto first_mode = out.ownership.ownership(first);
    const auto second_mode = out.ownership.ownership(second);
    if (const auto resource = resources.find(type); resource != resources.end()) {
      const auto& [mode, at] = resource->second;
      report({origin, "a tracked variant cannot also have a direct ownership mode", "policy.variant_mode",
              "keep ownership declarations on the alternatives when tracking the variant",
              {{std::format("this declaration marks the whole variant as {}", ownership_mode(mode)), at},
               {"a tracked variant follows the ownership obligation of its active alternative"}}});
    } else if (first_mode == Ownership::ordinary || second_mode == Ownership::ordinary ||
               ast::cv_of(first) != ast::Cv::none || ast::cv_of(second) != ast::Cv::none) {
      std::vector<PolicyProblemNote> notes;
      for (const auto& [alternative, mode] : {std::pair{first, first_mode}, std::pair{second, second_mode}}) {
        if (ast::cv_of(alternative) != ast::Cv::none)
          notes.push_back({std::format("alternative '{}' is cv-qualified", world.types.spell(alternative))});
        else if (mode == Ownership::ordinary)
          notes.push_back({std::format("alternative '{}' has no active ownership declaration", world.types.spell(alternative))});
      }
      report({origin, "a tracked variant requires two unqualified registered owners", "policy.variant_owners",
              "use unqualified alternatives with active affine or linear declarations", std::move(notes)});
    } else if (!out.ownership.transfers_on_move(first) || !out.ownership.transfers_on_move(second)) {
      std::vector<PolicyProblemNote> notes;
      for (const auto alternative : {first, second}) {
        if (!out.ownership.transfers_on_move(alternative))
          notes.push_back({std::format("alternative '{}' has no move-transfer contract", world.types.spell(alternative)),
                           resources.at(alternative).second});
      }
      report({origin, "a tracked variant requires move-transfer contracts for both alternatives", "policy.variant_move",
              "declare move transfer for each listed alternative if its move constructor transfers ownership", std::move(notes)});
    } else {
      out.ownership.variants.push_back({type, first, second, first_mode, second_mode});
      out.ownership.variant_storage_types.emplace_back(first, second);
      out.ownership.variant_member_types.push_back(first);
      out.ownership.variant_member_types.push_back(second);
    }
  }
  auto& member_types = out.ownership.variant_member_types;
  std::ranges::sort(member_types);
  member_types.erase(std::ranges::unique(member_types).begin(), member_types.end());
  std::ranges::sort(out.ownership.variant_storage_types);
  for (const auto& [operation, spec] : operations) {
    if (!compatible(world, out.ownership, operation.first, spec.first))
      report({spec.second, std::format("ownership operation signature does not match its contract and registered resource. '{}' has type '{}'",
                                       function_name(world, operation.first), function_type(world, operation.first)),
              "policy.operation_signature",
              std::format("for '{}', declare a non-variadic noexcept namespace function that can {}",
                          operation_contract(spec.first), operation_requirement(spec.first))});
    else out.ownership.operations.emplace_back(operation, spec.first);
  }
  return out;
}

}  // namespace ycxx::pipeline
