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

enum class PrototypeUse { declaration, definition, callback };

bool supported_prototype(ast::Interners& in, ast::QualType type, PrototypeUse use) {
  const bool direct_declaration = use == PrototypeUse::declaration;
  const auto canonical = in.canonical(type);
  if (!in.types.is<ast::TFunction>(canonical)) return false;
  const auto fn = in.types.get<ast::TFunction>(canonical);
  // N3096 §§6.7.6.3/1,4, 6.5.2.2/1, 6.9.1/3. A prototype may
  // return even an incomplete record. This admits no aggregate calls,
  // definitions or callback signatures.
  const bool record_result = direct_declaration && in.types.is<ast::TClass>(in.canonical(fn.ret));
  if (fn.linkage != ast::LangLinkage::c || fn.cv != ast::Cv::none || fn.ref != ast::RefQual::none ||
      fn.noexcept_ != ast::bool_value(in, false) ||
      (!record_result && !supported_type(in, fn.ret, true, direct_declaration)))
    return false;
  // A callback typedef can also take an opaque record pointer. It
  // cannot itself accept another callback or return a record pointer.
  const bool record_parameters = direct_declaration || use == PrototypeUse::callback ||
      (use == PrototypeUse::definition && fn.ret == ast::builtin(in, ast::Builtin::int_));
  return std::ranges::all_of(in.seqs.elements(fn.params), [&](ast::QualType parameter) {
    if (ast::is_pointer(in, parameter) && ast::is_array(in, ast::pointee_of(in, parameter)))
      return admitted_call_pointer(in, parameter);
    if (supported_type(in, parameter, false, record_parameters)) return true;
    // A declaration may take a direct pointer to an otherwise supported C
    // prototype (N3096 §§6.7.6.1, 6.7.6.3). Body parameters and signatures
    // nested more deeply remain outside this slice.
    const auto canonical_parameter = in.canonical(parameter);
    if (!direct_declaration || !in.types.is<ast::TPointer>(canonical_parameter)) return false;
    const auto pointee = in.types.get<ast::TPointer>(canonical_parameter).pointee;
    return supported_prototype(in, pointee, PrototypeUse::callback);
  });
}

}  // namespace

bool supported_scalar_prototype(ast::Interners& in, ast::QualType type) {
  return supported_prototype(in, type, PrototypeUse::callback);
}

// N3096 and N3220 §6.2.2/3–5. With no storage class only a function
// follows extern's inheritance rule. A plain object has external linkage.
ast::Linkage file_scope_linkage(ast::DeclKind kind, ast::Storage storage, ast::Linkage prior) {
  if (storage == ast::Storage::static_) return ast::Linkage::internal;
  if (storage == ast::Storage::extern_ || kind == ast::DeclKind::function) return prior;
  return ast::Linkage::external;
}

std::expected<FunctionDeclarationGroup, FunctionDeclarationError> FileScopeFunctions::declare(
    const FunctionDeclaration& declaration) {
  using enum FunctionDeclarationProblem;
  auto failure = [&](FunctionDeclarationProblem problem, std::optional<PrototypeSite> previous = std::nullopt) {
    return std::unexpected(FunctionDeclarationError{problem, declaration.prototype, previous});
  };

  const auto use = declaration.definition ? PrototypeUse::definition : PrototypeUse::declaration;
  if (!supported_prototype(in_, declaration.prototype.type, use))
    return failure(unsupported_type);
  const auto storage = declaration.storage;
  if (storage != ast::Storage::none && storage != ast::Storage::extern_ && storage != ast::Storage::static_)
    return failure(unsupported_storage);

  const auto prior = groups_.find(declaration.name);
  const auto inherited = prior == groups_.end() ? ast::Linkage::external : prior->second.linkage;
  const auto linkage = file_scope_linkage(ast::DeclKind::function, storage, inherited);

  if (prior != groups_.end()) {
    auto& group = prior->second;
    // Mixed internal and external linkage in one TU is undefined (§6.2.2/7).
    if (group.linkage != linkage) return failure(conflicting_linkage, group.first);
    // Both inputs have adjusted C parameter types. Canonical equality suffices
    // for these component types, including nominal record results in this TU
    // (N3096 §§6.7/4, 6.7.6.3/14).
    if (!in_.same_type(group.first.type, declaration.prototype.type)) return failure(incompatible_type, group.first);
    if (declaration.gnu_purity && group.first_gnu_purity &&
        declaration.gnu_purity->kind != group.first_gnu_purity->kind) {
      const PrototypeSite current{declaration.prototype.type, declaration.gnu_purity->at};
      const PrototypeSite previous{group.first.type, group.first_gnu_purity->at};
      return std::unexpected(FunctionDeclarationError{conflicting_gnu_purity, current, previous});
    }
    if (declaration.definition) {
      if (group.definition) return failure(duplicate_definition, group.definition);
      group.definition = declaration.prototype;
    }
    if (!group.first_gnu_purity) group.first_gnu_purity = declaration.gnu_purity;
    if (!group.first_gnu_nothrow) group.first_gnu_nothrow = declaration.gnu_nothrow;
    return group;
  }

  auto identity = ast::mix(ast::seed("ycxx.c23.ordinary.file_function_group"), owner_);
  identity = ast::mix(ast::mix(identity, in_.names.fp(declaration.name)), std::to_underlying(linkage));
  FunctionDeclarationGroup group{identity, linkage, declaration.prototype, std::nullopt,
                                 declaration.gnu_nothrow, declaration.gnu_purity};
  if (declaration.definition) group.definition = declaration.prototype;
  groups_.emplace(declaration.name, group);
  return group;
}

std::optional<FunctionDeclarationGroup> FileScopeFunctions::lookup(ast::NameId name) const {
  const auto found = groups_.find(name);
  if (found == groups_.end()) return std::nullopt;
  return found->second;
}

}  // namespace ycxx::c23
