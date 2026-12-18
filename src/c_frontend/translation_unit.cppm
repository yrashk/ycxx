// File-scope declarations and constant-return definitions in a preprocessed C23 unit.
export module ycxx.c23.translation_unit;

import std;
import ycxx.ast;
import ycxx.c23.builtin_specifiers;
import ycxx.c23.direct_prototype;
import ycxx.c23.function_declarations;
import ycxx.c23.int_return_body;
import ycxx.pp;

export namespace ycxx::c23 {

enum class TranslationUnitProblem {
  empty_translation_unit,
  missing_type_specifier,
  repeated_storage_class,
  unsupported_declaration_specifier,
  unsupported_declarator,
  expected_function_name,
  expected_declaration_end,
  missing_internal_function_definition,
  expected_typedef_name,
  unsupported_typedef_declarator,
  conflicting_typedef_type,
  ordinary_name_conflict,
};

using TranslationUnitFailure = std::variant<TranslationUnitProblem, BuiltinSpecifierError, PrototypeError,
                                            FunctionDeclarationError, IntReturnBodyError>;

struct TranslationUnitError {
  ast::Loc at;
  std::optional<ast::Loc> previous;
  TranslationUnitFailure failure;
};

struct FunctionDefinition {
  ast::BodySema body;
  ast::u32 begin;
};

struct FileScopeFunction {
  ast::NameId name;
  ast::DeclSema declaration;
  // The group as seen at this declaration, including any definition already seen.
  FunctionDeclarationGroup group;
  ast::u32 begin;
  ast::u32 end;
  std::optional<FunctionDefinition> definition;
};

// A consumer may publish the normalized declaration in its own entity table before
// the body refers to it. The source-level group and its compatibility rules are C's.
using BindFileFunction = std::function_ref<ast::EntityId(ast::NameId, const FunctionDeclarationGroup&)>;

// Analyze an already preprocessed C23 region. `owner` identifies the TU across edits and
// `source_item` anchors region token offsets until the resident item splitter supplies its
// own item coordinates. Without a binder, entity handles identify declarations within this TU.
std::expected<std::vector<FileScopeFunction>, TranslationUnitError> analyze_translation_unit(
    ast::Interners& in, const ast::Target& target, ast::Compatibility compatibility, ast::Fp128 owner,
    ast::ItemId source_item, const pp::Region& region, std::pmr::memory_resource* arena,
    std::optional<BindFileFunction> bind = std::nullopt);

std::string_view describe(const TranslationUnitFailure& failure);

}  // namespace ycxx::c23
