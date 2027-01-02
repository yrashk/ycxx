// C23 integer-returning bodies with automatic objects, control flow and pointer reads.
export module ycxx.c23.int_return_body;

import std;
import ycxx.ast;
import ycxx.c23.builtin_specifiers;
import ycxx.c23.function_declarations;
import ycxx.c23.direct_int_call;
import ycxx.c23.direct_prototype;
export import ycxx.c23.int_expression;
import ycxx.pp;
import ycxx.sema;

export namespace ycxx::c23 {

enum class IntReturnBodyProblem {
  expected_compound_statement,
  body_too_large,
  unsupported_function_type,
  unsupported_parameter_type,
  unsupported_local_declarator,
  duplicate_local_name,
  unknown_local_struct_tag,
  unknown_local_enum_tag,
  incomplete_local_struct,
  local_struct_storage_limit,
  missing_local_initializer,
  unsupported_local_initializer,
  excess_record_initializer,
  expected_array_designator_index,
  expected_array_designator_close,
  expected_array_designator_equal,
  negative_array_designator,
  array_designator_out_of_bounds,
  nonconstant_static_initializer,
  nonconstant_address_initializer,
  expected_static_array_bound,
  expected_static_array_bound_close,
  nonpositive_static_array_bound,
  static_array_bound_too_large,
  dense_static_array_initializer_too_large,
  expected_static_array_initializer,
  nonconstant_static_array_initializer,
  excess_local_array_initializer_elements,
  excess_static_array_initializer_elements,
  self_initializer,
  unsupported_statement,
  expected_goto_label,
  duplicate_label,
  undefined_label,
  goto_into_vm_scope,
  unsupported_label_transfer,
  label_budget_exceeded,
  missing_return_value,
  missing_record_pointer_return_value,
  unsupported_record_pointer_return_operand,
  undeclared_record_pointer_return_operand,
  incompatible_record_pointer_return_operand,
  value_in_void_return,
  expected_semicolon,
  expected_close_brace,
  unexpected_token_after_body,
  expected_if_open_paren,
  expected_if_close_paren,
  unsupported_pointer_parameter,
  missing_indirection_operand,
  unsupported_indirection,
  indirection_requires_pointer,
  unmodifiable_pointer_increment,
  unmodifiable_indexed_target,
  expected_for_open_paren,
  expected_for_header_semicolon,
  expected_for_close_paren,
  expected_for_step_target,
  unsupported_for_step_target,
  unexpected_for_step_tail,
  expected_switch_open_paren,
  expected_switch_close_paren,
  misplaced_case,
  misplaced_default,
  duplicate_case,
  duplicate_default,
  expected_case_colon,
  unsupported_case_value,
  case_entry_too_large,
  expected_do_while,
  misplaced_break,
  misplaced_continue,
  expected_while_open_paren,
  expected_while_close_paren,
  statement_nesting_too_deep,
  unsupported_while_assignment_target,
  expected_while_assignment,
  missing_comma_operand,
  too_many_comma_operands,
  missing_assignment_value,
  unsupported_compound_assignment_operand,
  unknown_local_union_tag,
  incomplete_local_union,
  excess_union_initializer,
};

struct ImplicitTag {
  ast::EntityId entity;
  ast::u32 token;
};

// Keep the shared semantic field and add the C declaration sites.
struct RecordMember : sema::FieldRec {
  ast::u32 name_token;
  std::optional<ImplicitTag> introduced_tag;
  std::optional<ast::u32> inline_record{};  // Index into the enclosing record's inline_records.
};

// Snapshot the tag at the declaration. A later definition cannot
// complete an earlier local object (N3096 §§6.7, 6.7.2.3).
struct LocalStructBinding {
  ast::QualType type;
  ast::u64 size;
  ast::u64 align;  // Zero for an incomplete tag.
  std::span<const RecordMember> members{};
  bool flexible = false;
  bool union_ = false;
};
// An ordinary typedef has already passed block-scope lookup. A tag
// instead uses the separate tag namespace at the written token.
struct LookupLocalTypes {
  std::function_ref<std::optional<LocalStructBinding>(ast::u32, std::optional<ast::QualType>,
                                                      std::optional<ast::u32>)> named;
  // A nested field carries its resolved tag identity, including unions.
  std::function_ref<std::optional<LocalStructBinding>(ast::QualType)> nested;
  LookupEnumTag enum_tag;
  // Consume one record definition and leave the declarator to the block.
  std::function_ref<std::optional<LocalStructBinding>(ast::u32&, const IntCallContext&)> define;
  std::function_ref<void(ast::u32, ast::u32)> note_designator;
  using PriorName = std::function_ref<std::optional<ast::u32>(ast::NameId)>;
  using BindEnumerator = std::function_ref<void(ast::NameId, ast::u32, IntEnumerator)>;
  std::function_ref<bool(ast::u32&, const IntCallContext&, PriorName, BindEnumerator)> define_enumerators;
  std::function_ref<void(ast::u32, ast::u32)> note_enumerator;
  std::function_ref<bool(ast::u32&, const IntCallContext&)> check_assertion;
  std::function_ref<bool(ast::u32, ast::u32)> declare_tag;
  std::function_ref<void(ast::u32)> restore_tags;
  std::optional<LookupEnumInteger> object_integer = std::nullopt;
};

struct IntReturnBodyError {
  ast::u32 token;
  std::variant<IntReturnBodyProblem, IntExpressionProblem, DirectIntCallProblem> problem;
  std::string detail{};
  std::optional<ast::u32> prior_token = std::nullopt;
  std::optional<ast::u32> callee_token = std::nullopt;
};

// Charge two dense handle sequences and any target bytes not already
// accounted for by the declaration. Check before collecting the prefix.
bool charge_dense_initializer(ast::u64& remaining, ast::u64 count, ast::u64 image_bytes_per_element);

// A complete static array needs handles at every level, and image
// bytes only at its leaves. A precharged image contributes zero bytes.
bool charge_static_array(ast::Interners& in, const ast::Target& target, ast::u64& remaining,
                         ast::QualType type, ast::u64 leaf_bytes, ast::u64 slots = 1);

// A fixed outer bound prepays all rows. For an inferred bound charge
// only growth, including holes skipped by the first or later designator.
bool prepare_static_row(ast::Interners& in, const ast::Target& target, ast::Compatibility compatibility,
                        std::vector<ast::ConstId>& values, ast::u32 index, ast::u64 count,
                        ast::u64& remaining, ast::QualType row, ast::u64 leaf_bytes);

// N3096 §§6.6 and 6.7.10. Leave a following designator for the
// selected subaggregate. Only the final index consumes the equals sign.
struct ArrayDesignator {
  ast::u32 index;
  bool chained;
};
// Check the typed value before narrowing or growing an inferred extent.
std::expected<ArrayDesignator, IntReturnBodyError> array_designator(
    ast::Interners& in, const ast::Target& target, const pp::Region& region, ast::ItemId item,
    ast::u32& pos, ast::u32 end, std::optional<ResolveIntLocal> resolve, const IntCallContext& scope,
    ast::u64 count, ast::u64 limit, lex::Tk continuation, IntReturnBodyProblem too_large);

// A braced row starts afresh. An elided row inherits prior cells.
std::vector<ast::ConstId> initial_row_values(ast::Interners& in, bool braced, ast::ConstId prior);

// Fixed lists have prepaid storage. An inferred list pays for each new
// slot once, including gaps, even if a later clause moves backwards.
bool prepare_static_element(std::vector<ast::ConstId>& values, ast::u32 index, ast::u64 count,
                            ast::u64& remaining, ast::u64 bytes);

// N3096 §6.7.10/11. Default and empty initialization of static scalars.
ast::ConstId static_scalar_zero(ast::Interners& in, const ast::Target& target, ast::QualType type);

// After assignment conversion, keep the stored field value in the
// semantic aggregate. The common object writer packs it at its bit offset.
ast::ConstId static_member_value(ast::Interners& in, const ast::Target& target,
                                 const sema::FieldRec& field, ast::ConstId value);

// Complete a checked positional prefix with typed zeros after list validation.
ast::ConstId complete_static_array(ast::Interners& in, const ast::Target& target, ast::QualType type,
                                           std::vector<ast::ConstId>& elements);

// The caller checks the string extent and charges dense storage first.
ast::ConstId static_string_array(ast::Interners& in, const ast::Target& target, ast::QualType type,
                                 std::span<const ast::u32> units);

// A TU supplies the enclosing function identity and the same constant
// initializer analysis as file scope. All token offsets are region-relative.
struct StaticLocalContext {
  std::function_ref<ast::EntityId(ast::NameId, ast::QualType, ast::u32 slot, ast::u32 token)> bind;
  // A bound retains its expression type. Initializers have a destination.
  std::function_ref<std::expected<ast::ConstId, IntReturnBodyError>(
      std::optional<ast::QualType>, ast::u32, ast::u32, IntCallContext)> evaluate;
  ast::Compatibility compatibility;
  ast::u64& remaining_table_bytes;
  ast::ItemId source_item{};
  std::optional<ReportWarning> warn = std::nullopt;
  // First block declarations have linkage but allocate no local storage.
  using DeclareExtern = std::function_ref<std::optional<ast::DeclRef>(ast::NameId, ast::QualType, ast::u32 token)>;
  std::optional<DeclareExtern> declare_extern = std::nullopt;
  struct Definition { ast::u32 begin, name; };
  std::optional<Definition> definition = std::nullopt;
  using DeclareFunction = std::function_ref<const ast::DeclSema*(ast::NameId, ast::QualType, ast::u32 token)>;
  std::optional<DeclareFunction> declare_function = std::nullopt;
};

// Parameter name offsets in the prototype must refer to identifiers in this region.
// [begin, end) encloses the body before region EOF. The resolver sees declarations in
// scope at the body. Errors identify a region token. The caller supplies its frame arena.
std::expected<ast::BodySema, IntReturnBodyError> analyze_int_return_body(
    ast::Interners& in, const ast::Target& target, const DirectPrototype& prototype,
    const pp::Region& region, ast::u32 begin, ast::u32 end, std::pmr::memory_resource* arena,
    LookupReturnFunction lookup, std::optional<NoteFunctionUse> note_function_use = std::nullopt,
    std::optional<LookupTypedef> lookup_typedef = std::nullopt, bool hosted_main = false,
    std::optional<LookupIntObject> lookup_object = std::nullopt,
    std::optional<StaticLocalContext> statics = std::nullopt,
    std::optional<LookupStructMember> lookup_member = std::nullopt,
    std::optional<LookupIntEnumerator> lookup_enumerator = std::nullopt,
    std::optional<ast::QualType> va_list_parameter = std::nullopt,
    std::optional<LookupLocalTypes> local_types = std::nullopt,
    std::optional<LookupEnumInteger> lookup_enum_integer = std::nullopt,
    std::optional<LookupEnumCall> enum_call = std::nullopt);

}  // namespace ycxx::c23
