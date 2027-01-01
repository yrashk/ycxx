module ycxx.c23.function_declarations;

import std;
import ycxx.ast;
import ycxx.c23.int_expression;

namespace ycxx::c23 {
namespace {

bool supported_type(const ast::Interners& in, ast::QualType type, bool allows_void, bool admits_record_pointer) {
  // An opaque record pointer has a known ABI before its pointee has a layout.
  if (admits_record_pointer && record_pointer(in, type)) return true;
  type = in.canonical(type);
  while (in.types.is<ast::TPointer>(type)) {
    type = in.canonical(in.types.get<ast::TPointer>(type).pointee);
    allows_void = true;
  }

  const auto builtin = ast::builtin_of(in, type);
  if (!builtin) return false;
  return (*builtin == ast::Builtin::void_ && allows_void) || *builtin == ast::Builtin::bool_ ||
      *builtin == ast::Builtin::char_ || ast::is_standard_signed(*builtin) || ast::is_standard_unsigned(*builtin) ||
      ast::is_standard_floating(*builtin);
}

enum class PrototypeUse { declaration, definition, callback, callback_declaration };

bool supported_prototype(ast::Interners& in, ast::QualType type, PrototypeUse use,
                         std::optional<LookupEnumInteger> lookup_enum_integer = std::nullopt,
                         std::set<ast::QualType>* checked_callbacks = nullptr,
                         std::optional<ast::QualType> va_list_parameter = std::nullopt,
                         std::optional<AdmitsRecordParameter> admits_record = std::nullopt) {
  const bool direct_declaration = use == PrototypeUse::declaration;
  const bool callback = use == PrototypeUse::callback || use == PrototypeUse::callback_declaration;
  const auto canonical = in.canonical(type);
  if (!in.types.is<ast::TFunction>(canonical)) return false;
  const auto fn = in.types.get<ast::TFunction>(canonical);
  // N3096 §§6.7.6.3/1,4, 6.5.2.2/1, 6.9.1/3. A prototype may
  // use even an incomplete record as a parameter or result. This
  // alone admits no aggregate calls, definitions or callbacks.
  const auto direct_record = [&](ast::QualType component) {
    return direct_declaration && in.types.is<ast::TClass>(in.canonical(component));
  };
  // N3096 §6.9.1. Definitions require a visible, supported layout
  // for both the result object and each incoming structure.
  const auto definition_record = [&](ast::QualType component) {
    return use == PrototypeUse::definition && in.types.is<ast::TClass>(component) &&
           admits_record && (*admits_record)(component);
  };
  const auto direct_enum = [&](ast::QualType component) {
    return !callback && in.types.is<ast::TEnum>(component) && lookup_enum_integer &&
           (*lookup_enum_integer)(component).has_value();
  };
  // N3096 §§6.7.6.1, 6.7.6.3. Direct functions can accept and return
  // pointers to first-order C prototypes.
  // Even in a definition the parameter is a pointer, not a call.
  // Validate its signature once. Check record completion and the
  // supported ABI shape at each call in source order.
  const auto direct_callback = [&](ast::QualType component) {
    if (callback || !ast::is_pointer(in, component)) return false;
    const auto pointee = in.canonical(ast::pointee_of(in, component));
    if (checked_callbacks && checked_callbacks->contains(pointee)) return true;
    if (!supported_callback_declaration(in, pointee)) return false;
    if (checked_callbacks) checked_callbacks->insert(pointee);
    return true;
  };
  const bool enum_result = direct_enum(fn.ret);
  if (fn.linkage != ast::LangLinkage::c || fn.cv != ast::Cv::none || fn.ref != ast::RefQual::none ||
      fn.noexcept_ != ast::bool_value(in, false) ||
      (!direct_record(fn.ret) && !definition_record(fn.ret) && !enum_result &&
       !(callback && in.types.is<ast::TClass>(fn.ret) && ast::cv_of(fn.ret) == ast::Cv::none) &&
       !supported_type(in, fn.ret, true, !callback) &&
       !direct_callback(fn.ret)))
    return false;
  // A callback typedef can also take an opaque record pointer. It
  // cannot itself accept another callback or return a record pointer.
  const bool record_parameters = direct_declaration || callback ||
      (use == PrototypeUse::definition && (admits_record_forwarding(in, fn.ret) || record_pointer(in, fn.ret)));
  return std::ranges::all_of(in.seqs.elements(fn.params), [&](ast::QualType parameter) {
    if (ast::is_pointer(in, parameter) && ast::is_array(in, ast::pointee_of(in, parameter)))
      return admitted_call_pointer(in, parameter);
    if (parameter == va_list_parameter) return direct_declaration && !fn.variadic;
    if (supported_type(in, parameter, false, record_parameters || enum_result)) return true;
    // N3096 §§6.7.6.1, 6.7.6.3. The written declarator checks the
    // referent. A pointer to its pointer needs no record layout.
    if (record_parameters && !callback && record_double_pointer(in, parameter)) return true;
    if (direct_record(parameter) || direct_enum(parameter)) return true;
    if (const auto pointee = enum_pointee(in, parameter))
      return direct_declaration && direct_enum(ast::without_cv(*pointee));
    if (use == PrototypeUse::callback_declaration && in.types.is<ast::TClass>(parameter)) return true;
    if (definition_record(parameter)) return true;
    return direct_callback(parameter);
  });
}

// N3096 §§6.7.3/11, 6.7.6.1/2. Preserve every pointee qualifier.
// Function parameters have already dropped their top-level qualifiers.
std::optional<ast::QualType> enum_integer_type(ast::Interners& in, ast::Compatibility mode,
                                               LookupEnumInteger lookup, ast::QualType type) {
  if (in.types.is<ast::TEnum>(type)) return lookup(type);
  const auto pointee = enum_pointee(in, type);
  // #4852. Clang accepts a qualified enum paired with itself
  // (handled by exact equality), but no qualified integer bridge.
  if (!pointee || (mode == ast::Compatibility::clang && ast::cv_of(*pointee) != ast::Cv::none))
    return std::nullopt;
  const auto integer = lookup(ast::without_cv(*pointee));
  if (!integer) return std::nullopt;
  return ast::with_cv(ast::pointer_to(in, ast::with_cv(*integer, ast::cv_of(*pointee))), ast::cv_of(type));
}

}  // namespace

std::optional<ast::QualType> enum_composite(ast::Interners& in, ast::Compatibility mode,
                                            LookupEnumInteger lookup, ast::QualType current, ast::QualType next) {
  // #4511, #5002. Only Clang selects the integer in both orders.
  // A later enum then compares against that integer. Never bridge
  // a mismatch by promotion or storage width.
  if (ast::cv_of(current) != ast::cv_of(next)) return std::nullopt;
  const bool prefer_integer = mode == ast::Compatibility::clang;
  if (enum_integer_type(in, mode, lookup, current) == next) return prefer_integer ? next : current;
  if (enum_integer_type(in, mode, lookup, next) == current) return prefer_integer ? current : next;
  return std::nullopt;
}

bool signed_integer_signature(ast::Interners& in, ast::QualType signature, LookupEnumInteger integer) {
  const auto fn = in.types.get<ast::TFunction>(signature);
  const auto params = in.seqs.elements(fn.params);
  const auto int_type = ast::builtin(in, ast::Builtin::int_);
  const auto compatible = [&](ast::QualType type) {
    return type == int_type || (in.types.is<ast::TEnum>(type) && integer(type) == int_type);
  };
  return !fn.variadic && compatible(fn.ret) &&
         (params.empty() || (params.size() == 1 && compatible(params.front())));
}

bool supported_scalar_prototype(ast::Interners& in, ast::QualType type) {
  return supported_prototype(in, type, PrototypeUse::callback);
}

bool supported_callback_declaration(ast::Interners& in, ast::QualType type) {
  return supported_prototype(in, type, PrototypeUse::callback_declaration);
}

// N3096 and N3220 §6.2.2/3–5. With no storage class only a function
// follows extern's inheritance rule. A plain object has external linkage.
ast::Linkage file_scope_linkage(ast::DeclKind kind, ast::Storage storage, ast::Linkage prior) {
  if (storage == ast::Storage::static_) return ast::Linkage::internal;
  if (storage == ast::Storage::extern_ || kind == ast::DeclKind::function) return prior;
  return ast::Linkage::external;
}

std::expected<FunctionDeclarationGroup, FunctionDeclarationError> FileScopeFunctions::declare(
    const FunctionDeclaration& declaration, std::optional<LookupEnumInteger> lookup_enum_integer,
    std::optional<ast::QualType> va_list_parameter, std::optional<AdmitsRecordParameter> admits_record) {
  using enum FunctionDeclarationProblem;
  auto failure = [&](FunctionDeclarationProblem problem, std::optional<PrototypeSite> previous = std::nullopt) {
    return std::unexpected(FunctionDeclarationError{problem, declaration.prototype, previous});
  };

  const auto& asm_label = declaration.asm_label;
  const auto label_failure = [&](FunctionDeclarationProblem problem, std::optional<PrototypeSite> previous = {}) {
    return std::unexpected(FunctionDeclarationError{problem, {declaration.prototype.type, asm_label->at}, previous});
  };

  const auto use = declaration.definition ? PrototypeUse::definition : PrototypeUse::declaration;
  const auto canonical = in_.canonical(declaration.prototype.type);
  if (!in_.types.is<ast::TFunction>(canonical)) return failure(unsupported_type);
  const auto incoming = in_.types.get<ast::TFunction>(canonical);
  const auto params = in_.seqs.elements(incoming.params);
  const auto enumeration = [&](ast::QualType p) {
    return in_.types.is<ast::TEnum>(p) || enum_pointee(in_, p).has_value();
  };
  const bool enum_parameter = std::ranges::any_of(params, enumeration);
  const bool enum_component = enumeration(incoming.ret) || enum_parameter;
  if (!supported_prototype(in_, canonical, use, lookup_enum_integer, &checked_callbacks_, va_list_parameter, admits_record))
    return failure(unsupported_type);
  const auto storage = declaration.storage;
  if (storage != ast::Storage::none && storage != ast::Storage::extern_ && storage != ast::Storage::static_)
    return failure(unsupported_storage);

  const auto remember = [&](State& state) {
    if (!enum_component) return;
    if (!state.group.first_enum_component) {
      state.group.first_enum_component = declaration.prototype;
      state.enum_sites.resize(params.size() + 1);
    }
    const auto note = [&](std::size_t index, ast::QualType type) {
      if (enumeration(type) && !state.enum_sites[index]) state.enum_sites[index] = declaration.prototype;
    };
    note(0, incoming.ret);
    for (std::size_t i = 0; i < params.size(); ++i) note(i + 1, params[i]);
  };
  const auto prior = groups_.find(declaration.name);
  const auto inherited = prior == groups_.end() ? ast::Linkage::external : prior->second.group.linkage;
  const auto linkage = file_scope_linkage(ast::DeclKind::function, storage, inherited);
  if (asm_label && (linkage != ast::Linkage::external || declaration.definition))
    return label_failure(unsupported_asm_label_scope);

  if (prior != groups_.end()) {
    auto& [group, enum_sites, first_use] = prior->second;
    // Mixed internal and external linkage in one TU is undefined (§6.2.2/7).
    if (group.linkage != linkage) return failure(conflicting_linkage, group.first);
    // N3096 §§6.2.7/3–4, 6.7/4, 6.7.6.3/14. Keep a nominal
    // witness for each slot even if the visible type is an integer.
    auto visible = group.visible.type;
    if (visible != canonical) {
      auto composite = in_.types.get<ast::TFunction>(visible);
      const auto old = in_.seqs.elements(composite.params);
      if (!lookup_enum_integer || composite.noexcept_ != incoming.noexcept_ ||
          composite.variadic != incoming.variadic || composite.cv != incoming.cv || composite.ref != incoming.ref ||
          composite.linkage != incoming.linkage || old.size() != params.size())
        return failure(incompatible_type, group.first);
      const auto original = in_.types.get<ast::TFunction>(in_.canonical(group.first.type));
      const auto first = in_.seqs.elements(original.params);
      std::vector<ast::QualType> merged(old.begin(), old.end());
      std::optional<PrototypeSite> conflict;
      // N3096 §§6.2.5/25, 6.2.7/3. Apply the same recursive
      // composition to the result (slot zero) and adjusted parameters.
      const auto combine = [&](std::size_t index, ast::QualType initial, ast::QualType& current,
                               ast::QualType next) {
        if (current == next) return true;
        if (const auto joined = enum_composite(in_, mode_, *lookup_enum_integer, current, next)) {
          current = *joined;
          return true;
        }
        // A distinct enum can agree with the first integer but
        // conflict with an intervening enum at this same position.
        if (initial == current || enum_integer_type(in_, mode_, *lookup_enum_integer, next) != initial) return false;
        const auto& site = *enum_sites[index];
        if (!conflict || site.at.offset < conflict->at.offset) conflict = site;
        return true;
      };
      if (!combine(0, original.ret, composite.ret, incoming.ret)) return failure(incompatible_type, group.first);
      for (std::size_t i = 0; i < params.size(); ++i)
        if (!combine(i + 1, first[i], merged[i], params[i])) return failure(incompatible_type, group.first);
      if (conflict) return failure(incompatible_type, conflict);
      composite.params = in_.intern_seq(std::span<const ast::QualType>(merged));
      visible = in_.intern_type(composite);
    }
    // N3096 §§6.2.7, 6.9.1. After reconciliation every prior
    // spelling of a signed int slot must itself be int or a compatible
    // enum. Pointer composites (including Clang's int *) cannot qualify.
    const bool mixed = group.first_distinct || canonical != in_.canonical(group.first.type);
    if (mixed && (enum_component || group.first_enum_component) &&
        !(lookup_enum_integer && signed_integer_signature(in_, visible, *lookup_enum_integer))) {
      if (group.definition || declaration.definition)
        return failure(unsupported_enum_prototype_definition, group.definition.value_or(group.first));
      if (first_use)
        return failure(unsupported_enum_prototype_after_use, PrototypeSite{group.first.type, *first_use});
    }
    if (declaration.gnu_purity && group.first_gnu_purity &&
        declaration.gnu_purity->kind != group.first_gnu_purity->kind) {
      const PrototypeSite current{declaration.prototype.type, declaration.gnu_purity->at};
      const PrototypeSite previous{group.first.type, group.first_gnu_purity->at};
      return std::unexpected(FunctionDeclarationError{conflicting_gnu_purity, current, previous});
    }
    if (asm_label) {
      if (group.asm_label && group.asm_label->spelling != asm_label->spelling)
        return label_failure(conflicting_asm_label, PrototypeSite{group.first.type, group.asm_label->at});
      if (!group.asm_label) {
        if (first_use) return label_failure(asm_label_after_use, PrototypeSite{group.first.type, *first_use});
        if (group.definition) return label_failure(asm_label_after_use, group.definition);
        group.asm_label = asm_label;
      }
    }
    if (declaration.definition) {
      if (group.definition) return failure(duplicate_definition, group.definition);
      group.definition = declaration.prototype;
    }
    if (mixed && !group.first_distinct) group.first_distinct = declaration.prototype;
    remember(prior->second);
    group.visible = {visible, declaration.prototype.at};
    if (!group.first_gnu_purity) group.first_gnu_purity = declaration.gnu_purity;
    if (!group.first_gnu_nothrow) group.first_gnu_nothrow = declaration.gnu_nothrow;
    return group;
  }

  auto identity = ast::mix(ast::seed("ycxx.c23.ordinary.file_function_group"), owner_);
  identity = ast::mix(ast::mix(identity, in_.names.fp(declaration.name)), std::to_underlying(linkage));
  FunctionDeclarationGroup group{identity, linkage, declaration.prototype, std::nullopt,
                                 declaration.gnu_nothrow, declaration.gnu_purity};
  if (declaration.definition) group.definition = declaration.prototype;
  group.asm_label = asm_label;
  group.visible = {canonical, declaration.prototype.at};
  auto& state = groups_.emplace(declaration.name, State{group}).first->second;
  remember(state);
  return state.group;
}

std::optional<FunctionDeclarationGroup> FileScopeFunctions::lookup(ast::NameId name) const {
  const auto found = groups_.find(name);
  if (found == groups_.end()) return std::nullopt;
  return found->second.group;
}

void FileScopeFunctions::note_use(ast::NameId name, ast::Loc at) {
  const auto found = groups_.find(name);
  if (found != groups_.end() && !found->second.first_use) found->second.first_use = at;
}

}  // namespace ycxx::c23
