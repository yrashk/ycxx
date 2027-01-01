// File-scope declarations and definitions in a preprocessed C23 unit.
export module ycxx.c23.translation_unit;

import std;
import ycxx.ast;
import ycxx.c23.builtin_specifiers;
import ycxx.c23.direct_prototype;
import ycxx.c23.function_declarations;
import ycxx.c23.int_return_body;
import ycxx.pp;
import ycxx.sema;

export namespace ycxx::c23 {

enum class TranslationUnitProblem {
  empty_translation_unit,
  missing_type_specifier,
  missing_declaration_after_gnu_extension,
  repeated_storage_class,
  unsupported_declaration_specifier,
  unsupported_declarator,
  expected_function_name,
  expected_alignment_open_paren,
  expected_alignment_close_paren,
  unsupported_alignment_operand,
  invalid_alignment_type,
  invalid_alignment_value,
  unsupported_alignment_value,
  invalid_alignment_declaration,
  unsupported_aligned_object,
  alignment_below_natural,
  unsupported_alignment_redeclaration,
  expected_object_declarator,
  expected_declaration_end,
  invalid_gnu_function_attribute,
  unsupported_gnu_function_attribute,
  invalid_gnu_asm_label,
  invalid_gnu_asm_label_string,
  unsupported_gnu_asm_label_position,
  gnu_nothrow_arguments,
  unsupported_gnu_malloc_arguments,
  unsupported_gnu_malloc_result,
  gnu_noreturn_arguments,
  gnu_warn_unused_result_arguments,
  unsupported_gnu_warn_unused_result_void_return,
  gnu_pure_arguments,
  unsupported_gnu_pure_void_return,
  gnu_const_arguments,
  unsupported_gnu_const_void_return,
  unsupported_gnu_nonnull_arguments,
  gnu_nonnull_parameter_index,
  gnu_nonnull_parameter_type,
  invalid_gnu_format_arguments,
  unsupported_gnu_format_selector,
  unsupported_gnu_function_attribute_position,
  unsupported_gnu_always_inline_position,
  gnu_always_inline_arguments,
  object_name_conflict,
  incompatible_object_type,
  unsupported_object_array_bound,
  incomplete_internal_tentative_array,
  empty_initializer_for_incomplete_array,
  unsupported_string_array_initializer,
  string_array_too_short,
  unsupported_static_const_array_initializer,
  expected_array_designator_index,
  expected_array_designator_close,
  expected_array_designator_equal,
  negative_array_designator,
  array_designator_out_of_bounds,
  expected_array_initializer_element,
  expected_array_initializer_separator,
  expected_array_initializer_end,
  excess_array_initializer_elements,
  invalid_object_initializer_literal,
  unsupported_array_initializer_literal,
  dense_array_initializer_too_large,
  static_array_budget_exceeded,
  invalid_object_array_bound,
  object_array_bound_too_large,
  unsupported_mixed_object_linkage,
  static_record_budget_exceeded,
  expected_initializer_member,
  unknown_initializer_member,
  expected_designator_equal,
  excess_record_initializer_elements,
  unsupported_object_initializer,
  invalid_object_initializer,
  duplicate_initialized_object,
  missing_internal_function_definition,
  inline_requires_function,
  hosted_inline_main,
  unsupported_external_inline,
  unsupported_record_member,
  function_member_type,
  incomplete_record_member,
  record_nesting_too_deep,
  unsupported_member_declarator,
  unsupported_unnamed_bit_field,
  unsupported_union_bit_field,
  unsupported_bit_field_target,
  unsupported_bit_field_type,
  unsupported_bit_field_width,
  invalid_bit_field_width,
  invalid_padding_width,
  unsupported_member_array_bound,
  variably_modified_member,
  unsupported_flexible_member,
  flexible_member_without_prefix,
  flexible_member_in_union,
  flexible_record_element,
  unsupported_member_array_rank,
  expected_member_array_close,
  duplicate_member,
  unsupported_record_layout,
  unsupported_record_use,
  unsupported_record_return_type,
  unknown_return_struct_tag,
  conflicting_tag_kind,
  unsupported_fixed_enum_base,
  invalid_fixed_enum_base,
  incompatible_fixed_enum_base,
  duplicate_fixed_enum_definition,
  unsupported_repeated_enum_definition,
  fixed_enumerator_out_of_range,
  fixed_enumerator_successor_overflow,
  unsupported_fixed_enum_declarator,
  unsupported_enum_target,
  expected_enumerator,
  enumerator_name_conflict,
  invalid_enumerator_value,
  unsupported_enumerator_value,
  enumerator_out_of_range,
  unsupported_enum_declarator,
  unsupported_qualified_enum_result,
  incompatible_struct_definition,
  incompatible_union_definition,
  expected_typedef_name,
  unsupported_typedef_declarator,
  invalid_gnu_typedef_mode_attribute,
  unsupported_gnu_typedef_mode,
  unsupported_gnu_typedef_mode_base,
  unsupported_gnu_typedef_mode_target,
  unsupported_builtin_va_list_use,
  restricted_function_pointer,
  unsupported_array_typedef_element,
  expected_array_typedef_bound,
  expected_array_typedef_close_bracket,
  unsupported_array_typedef_bound,
  undeclared_array_typedef_bound_name,
  nonpositive_array_typedef_bound,
  array_typedef_bound_too_large,
  conflicting_typedef_type,
  ordinary_name_conflict,
  expected_assertion_open_paren,
  expected_assertion_close_paren,
  expected_assertion_end,
  unsupported_assertion_message,
  excess_union_initializer_elements,
  unknown_union_initializer_member,
  static_union_budget_exceeded,
};

struct ObjectInitializerError {
  std::string detail;
  bool address = false;
};

struct MemberArrayBoundEvaluationError {
  std::string detail;
};

struct EnumeratorEvaluationError {
  std::string detail;
};

struct StaticAssertionError {
  enum class Kind { ineligible, unsupported, evaluation, failed };
  Kind kind;
  std::string detail;
};

enum class GnuFormatFamily { printf, scanf };

struct GnuFormatError {
  enum class Reason { string_index, string_type, variadic_index, unsupported_va_list };
  GnuFormatFamily family;
  Reason reason;
};

using TranslationUnitFailure = std::variant<TranslationUnitProblem, BuiltinSpecifierError, PrototypeError,
                                            FunctionDeclarationError, IntReturnBodyError, StaticAssertionError,
                                            ObjectInitializerError, MemberArrayBoundEvaluationError,
                                            EnumeratorEvaluationError, GnuFormatError>;

struct TranslationUnitError {
  ast::Loc at;
  std::optional<ast::Loc> previous;
  TranslationUnitFailure failure;
};

struct FunctionDefinition {
  ast::BodySema body;
  ast::u32 begin;
  // Body slot and region token of each static object's identifier,
  // including declarations in nested blocks.
  std::vector<std::pair<ast::u32, ast::u32>> static_locals;
};

// Validated GNU format declaration data, separate from C function types.
struct GnuFormat {
  GnuFormatFamily family;
  ast::u32 attribute_token, selector_token, string_index_token, first_to_check_token;
  ast::u32 string_index, first_to_check;
};

struct FileScopeFunction {
  ast::NameId name;
  ast::DeclSema declaration;
  // The group as seen at this declaration, including any definition already seen.
  FunctionDeclarationGroup group;
  ast::u32 begin;
  ast::u32 end;
  std::optional<FunctionDefinition> definition;
  // DeclSema has the canonical signature. Preserve aliases on the result
  // itself and on the pointed-to type in a direct pointer declarator.
  ast::QualType written_return_type;
  // Retain repeated C function specifiers independently of C++ inline flags.
  // A list shares one set of specifiers, even for many repeated tokens.
  std::shared_ptr<const std::vector<ast::u32>> inline_sites{};
  // Source anchors in written order within each attribute kind.
  std::vector<ast::u32> gnu_nothrow_tokens{};
  std::vector<ast::u32> gnu_nonnull_tokens{};
  std::optional<ast::u32> gnu_always_inline_token{};
  // The two spellings have independent namespaces and source anchors.
  std::optional<PrototypeStructTagUse> return_struct_tag{};
  std::optional<PrototypeTypedefUse> return_record_typedef{};
  std::vector<ParameterDeclaration> written_parameters{};
  std::vector<ast::u32> gnu_const_tokens{};
  std::vector<ast::u32> gnu_pure_tokens{};
  std::vector<ast::u32> gnu_warn_unused_result_tokens{};
  std::vector<ast::u32> gnu_noreturn_tokens{};
  std::vector<ast::u32> gnu_malloc_tokens{};
  std::vector<GnuFormat> gnu_formats{};
  std::optional<FunctionAsmLabel> written_asm_label{};
  std::optional<PrototypeTypedefUse> return_enum_typedef{};
  bool enum_prototype_group = false;
  std::span<const ast::u32> inline_tokens() const {
    if (!inline_sites) return {};
    return *inline_sites;
  }
};

struct FileScopeIntInitializer {
  ast::u32 definition_token;
  ast::ConstId value;
};

struct FileScopeObjectAlignment {
  ast::u32 bytes;
  ast::u32 token;
};

struct FileScopeObjectAlignmentDeclaration {
  ast::u32 name_token;
  std::shared_ptr<const std::vector<FileScopeObjectAlignment>> specifiers;
};

struct FileScopeIntObject {
  ast::NameId name;
  ast::EntityId entity;
  ast::Linkage linkage;
  ast::QualType type;  // First scalar spelling or array type after end-of-TU completion.
  ast::u32 first_token;
  std::optional<ast::u32> first_tentative;
  std::optional<FileScopeIntInitializer> initializer;
  // Identifier of the first declaration that supplied an explicit or inferred bound.
  std::optional<ast::u32> first_bound = std::nullopt;
  // The effective written request, including zero, is separate from the type.
  std::optional<FileScopeObjectAlignment> alignment = std::nullopt;
  // Keep every specifier, including weaker and zero requests, in source order.
  std::vector<FileScopeObjectAlignmentDeclaration> written_alignments{};
  std::optional<ast::u32> first_unaligned_tentative = std::nullopt;
};

struct FileScopeTypeAlias {
  ast::NameId name;
  ast::QualType type;
  ast::EntityId entity;
  ast::u32 first_token;
};

struct FileScopeRecord {
  ast::QualType type;
  ast::EntityId alias;
  // For a bare synonym both tokens identify its ordinary declaration.
  // Otherwise name_token identifies the tag, typedef or inline member name.
  ast::u32 struct_token, name_token;
  // A forward publishes only the declaration. A later definition
  // contributes its members in source order without moving the anchor.
  std::vector<RecordMember> members;
  std::optional<ast::u32> declaration_token;
  ast::u32 alias_token;  // Used only for a fresh alias.
  bool union_ = false;  // Layout discriminator for definitions with members.
  std::vector<FileScopeRecord> inline_records{};
  std::vector<sema::UnnamedBitFieldRec> unnamed_bit_fields{};
};

struct FileScopeEnumeratorSource {
  ast::u32 token;
  // A fixed enumerator has the nominal type with an underlying integer
  // value. Ordinary enumerators in this subset have type and value int.
  ast::ConstId value;
  ast::QualType type;
  ast::ConstId initializer = ast::ConstId::none;  // Before conversion, absent for an implicit value.
};

struct FileScopeEnum {
  ast::QualType type;
  ast::u32 enum_token;
  sema::EnumRec record;
  // In the same order as record.enumerators, whose values use the compatible type.
  std::vector<FileScopeEnumeratorSource> sources;
  std::optional<ast::u32> tag_token = std::nullopt;
  std::optional<ast::u32> definition_token = std::nullopt;  // Defining tag, distinct from a prior declaration.
};

struct FileScopeDeclarations {
  std::vector<FileScopeEnum> enums;
  std::vector<FileScopeRecord> records;
  // Array, enum, function and va_list aliases in source order. Record aliases accompany their records.
  std::vector<FileScopeTypeAlias> standalone_aliases;
  std::vector<FileScopeFunction> functions;
  // Both direct declarations and grouped callback typedefs contribute
  // written references. A callback typedef has no FileScopeFunction.
  std::vector<std::pair<ast::NameId, ParameterArray>> prototype_arrays;
  std::vector<PrototypeStructTagUse> parameter_struct_tags;
  std::vector<PrototypeStructTagUse> result_struct_tags;
  std::vector<PrototypeTypedefUse> record_parameter_typedefs;
  std::vector<PrototypeTypedefUse> callback_parameter_typedefs;
  std::vector<PrototypeTypedefUse> local_record_typedefs;
  std::vector<PrototypeTypedefUse> function_member_typedefs;
  std::vector<FileScopeIntObject> objects;
  // TU token and semantic node for each checked assertion declaration.
  std::vector<std::pair<ast::u32, ast::NodeId>> static_assertions;
  // Use and declaration tokens survive interning of equal int values.
  std::vector<std::pair<ast::u32, ast::u32>> assertion_enumerators;
  std::vector<std::pair<ast::u32, ast::u32>> member_bound_enumerators;
  std::vector<std::pair<ast::u32, ast::u32>> body_enumerators;
  std::vector<std::pair<ast::u32, ast::u32>> record_type_uses;
  std::vector<std::pair<ast::u32, ast::u32>> enum_tag_uses;
  std::vector<std::pair<ast::u32, ast::u32>> layout_references;
  std::vector<std::pair<ast::u32, ast::u32>> local_struct_tags;
};

// A consumer may publish the normalized declaration in its own entity table before
// the body refers to it. The source-level group and its compatibility rules are C's.
using BindFileFunction = std::function_ref<ast::EntityId(ast::NameId, const FunctionDeclarationGroup&)>;

// Bind the object with its canonical type and resolved linkage before body analysis.
using BindFileIntObject = std::function_ref<ast::EntityId(ast::NameId, ast::QualType, ast::Linkage)>;

using BindEntity = std::function_ref<ast::EntityId(sema::EntityRec)>;

// Hosted startup supplies argc and argv. The freestanding entry path
// still admits only the zero-parameter form.
bool supported_main_signature(ast::Interners& in, const ast::TFunction& function, bool hosted);

// Analyze an already preprocessed C23 region. `owner` identifies the TU across edits and
// `source_item` anchors region token offsets until the resident item splitter supplies its
// own item coordinates. Without a binder, entity handles identify declarations within this TU.
std::expected<FileScopeDeclarations, TranslationUnitError> analyze_translation_unit(
    ast::Interners& in, const ast::Target& target, ast::Compatibility compatibility, ast::Fp128 owner,
    ast::ItemId source_item, const pp::Region& region, std::pmr::memory_resource* arena,
    std::optional<BindFileFunction> bind = std::nullopt, bool hosted = false,
    std::optional<BindFileIntObject> bind_object = std::nullopt,
    std::optional<BindEntity> bind_entity = std::nullopt,
    std::optional<ReportWarning> warn = std::nullopt, std::optional<ast::QualType> builtin_va_list = std::nullopt);

std::string describe(const TranslationUnitFailure& failure);

}  // namespace ycxx::c23
