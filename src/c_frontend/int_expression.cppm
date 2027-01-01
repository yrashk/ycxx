// Ordinary C23 integer constants, integer operands, direct calls, and integer arithmetic.
export module ycxx.c23.int_expression;

import std;
import ycxx.ast;
import ycxx.c23.builtin_specifiers;
import ycxx.c23.function_declarations;
import ycxx.lex;
import ycxx.pp;
import ycxx.sema;
import ycxx.sema.closed_predicate;

export namespace ycxx::c23 {

// Token offsets are relative to the supplied file or body span.
ast::u32 initializer_end(std::span<const lex::Tok> tokens, ast::u32 pos, lex::Tk closing);

// N3096 §6.7.10. An elided row consumes just its own elements.
// Leave its final comma or the enclosing closing brace to the parent.
// An explicit list can still designate an earlier slot at capacity.
// A designator belongs to the nearest explicitly braced list.
constexpr bool array_list_end(lex::Tk token, lex::Tk following, bool braced, ast::u64 next, ast::u64 bound) {
  return token == lex::Tk::r_brace ||
         (!braced && (next == bound || (token == lex::Tk::comma && following == lex::Tk::l_square)));
}

struct ScalarInitializerRange {
  ast::u32 begin, end, next;
  // Only {} consumes a closing brace without an expression.
  bool empty_braces() const { return begin == end && next != end; }
};

// An error locates the offending token.
std::expected<ScalarInitializerRange, ast::u32> scalar_initializer_range(
    std::span<const lex::Tok> tokens, ast::u32 pos);

enum class IntExpressionProblem {
  invalid_range,
  expected_expression,
  expected_close_paren,
  expected_conditional_colon,
  unsupported_token,
  unsupported_unary_operator,
  unsupported_address_operand,
  unsupported_infix_operator,
  invalid_assignment_target,
  invalid_pointer_compound,
  invalid_update_target,
  unsupported_literal_type,
  unresolved_identifier,
  unsupported_identifier_operand,
  unsupported_callback_member_base,
  unknown_callback_member,
  unsupported_callback_member_type,
  volatile_negated_pointer_member,
  unsupported_callback_null_cast,
  nonzero_callback_null_cast,
  incompatible_callback_pointer_types,
  incompatible_record_pointer_types,
  unsupported_comparison_member_base,
  unsupported_comparison_member_type,
  incomplete_subscript_element,
  incomplete_structure_destination,
  unmodifiable_structure_destination,
  incompatible_structure_source,
  unsupported_record_compatibility,
  incompatible_structure_initializer,
  unsupported_structure_return_operand,
  unsupported_volatile_structure_initializer,
  unsupported_volatile_structure_copy,
  unsupported_flexible_structure_copy,
  unsupported_scalar_member_base,
  unsupported_scalar_member_type,
  invalid_bit_field_operand,
  unsupported_indirect_store_member,
  unsupported_context_member_type,
  context_discards_qualifiers,
  unsupported_link_value_base,
  unsupported_link_value_type,
  unsupported_member_assignment_base,
  expected_assignment_member,
  unknown_assignment_member,
  unmodifiable_assignment_member,
  unsupported_assignment_member_type,
  unsupported_indexed_member,
  expected_member_assignment_operator,
  unsupported_member_assignment_value,
  unsupported_member_chain,
  unsupported_callback_assignment_value,
  incompatible_callback_assignment_value,
  unsupported_nested_call,
  unsupported_unevaluated_call,
  invalid_integer_constant,
  unsupported_integer_constant,
  invalid_character_constant,
  unsupported_character_prefix,
  unsupported_multicharacter_constant,
  unsupported_character_code_unit,
  unsupported_character_spelling,
  nested_too_deeply,
  unsupported_compound_literal_context,
  unsupported_compound_literal_type,
  incomplete_compound_literal_type,
  unsupported_compound_literal_storage,
  unsupported_compound_literal_initializer,
  excess_compound_literal_initializer,
  expected_compound_literal_close_brace,
  expected_generic_open_paren,
  expected_generic_comma,
  unsupported_generic_controller,
  invalid_generic_type,
  unsupported_generic_type,
  expected_generic_colon,
  duplicate_generic_type,
  duplicate_generic_default,
  unmatched_generic_type,
  expected_generic_close_paren,
  unsupported_body_int_cast_type,
  unsupported_sizeof_operand,
  expected_alignof_open_paren,
  expected_alignof_close_paren,
  invalid_alignof_type,
  incomplete_alignof_type,
  unsupported_alignof_operand,
  invalid_sizeof_type,
  incomplete_sizeof_type,
  invalid_offset_type,
  invalid_offset_member,
  unsupported_offset_index,
  expected_direct_offset,
  invalid_pointer_equality_operand,
  invalid_pointer_order,
  invalid_boolean_pointer_compound,
  invalid_pointer_conditional,
  invalid_void_conditional,
  nonzero_null_pointer_cast,
  nonzero_pointer_assignment,
  unsupported_pointer_assignment,
  record_store_qualifiers,
  record_store_target,
  record_store_operator,
  record_store_cast,
  record_store_type,
  record_member_cast_type,
  record_member_cast_source,
  record_store_value,
  unsupported_enum_call_result,
  mixed_enum_call_prototypes,
  expected_enum_guard_equality,
  expected_guard_enumerator,
  trailing_enum_guard_operand,
  incomplete_pointer_arithmetic,
};

enum class DirectIntCallProblem {
  invalid_range,
  unsupported_designator,
  unresolved_function,
  unsupported_prototype,
  expected_open_paren,
  expected_close_paren,
  expected_argument,
  unsupported_argument,
  unsupported_address_operand,
  incompatible_address_argument,
  pointer_argument_requires_address,
  nonzero_pointer_argument,
  nullptr_requires_pointer,
  discarded_pointer_qualifiers,
  invalid_integer_constant,
  wrong_argument_count,
  unexpected_token_after_call,
  unsupported_callback_prototype,
  unsupported_pointer_to_enum_parameter,
};

struct DirectIntCallError {
  ast::u32 token;
  DirectIntCallProblem problem;
  // The standalone call API also retains the precise expression failure.
  std::optional<IntExpressionProblem> argument = std::nullopt;
};

struct IntExpressionError {
  ast::u32 token;
  IntExpressionProblem problem;
  std::optional<DirectIntCallProblem> call = std::nullopt;
  // Distinguish a nested update or assignment from one applied to the
  // entire statement designator.
  std::optional<ast::u32> update_begin = std::nullopt;
  std::optional<ast::u32> prior_token = std::nullopt;
  std::optional<ast::u32> callee_token = std::nullopt;
};

struct IntExpression {
  ast::NodeId node;
  ast::QualType type;
  ast::ValueCategory category = ast::ValueCategory::prvalue;
  // Present only on a direct array conversion. Parentheses and _Generic
  // group its lvalue operand, preserving it for sizeof and unary &.
  std::optional<ast::QualType> array_type = std::nullopt;
  // The written integer literal, nullptr or checked (void *) null cast.
  // Preserve through grouping, never through arithmetic or a store.
  std::optional<ast::u32> constant_token = std::nullopt;

  // Keep the field declaration for callback comparison and assignment notes.
  std::optional<ast::u32> member_declaration = std::nullopt;

  // N3096 §§6.3.1.1, 6.5.3.2, 6.5.3.4. A field's declared
  // type alone determines neither promotion nor addressability.
  ast::u8 bit_width = 0;
  ast::u32 bit_token = 0;
  // The compatible integer drives arithmetic. Grouping, comma and
  // generic selection retain the original enumeration for type matching.
  std::optional<ast::QualType> nominal_enum = std::nullopt;

  bool direct_call() const {
    return ast::kind_of(node) == ast::Nodes::index_of<ast::Call>() ||
           ast::kind_of(node) == ast::Nodes::index_of<ast::UnsequencedCall>();
  }
};

// Resolve a name to the body slot of a scoped scalar object.
using ResolveIntLocal = std::function_ref<std::expected<ast::u32, IntExpressionProblem>(ast::NameId)>;

// Resolve a visible file-scope object with its type at this point in the TU.
using LookupIntObject = std::function_ref<std::optional<ast::DeclRef>(ast::NameId)>;

using LookupReturnFunction = std::function_ref<const ast::DeclSema*(ast::NameId)>;

// The translation unit checks calls against definitions after all declarations.
using NoteFunctionUse = std::function_ref<void(ast::NameId, ast::u32, ast::Linkage)>;

// Report at a region-relative token. Promotion and suppression belong to the driver.
using ReportWarning = std::function_ref<void(ast::u32, lex::Warning, std::string_view)>;

struct StructMember {
  struct Enclosing {
    sema::FieldRec field;
    ast::u32 ordinal;
  };
  sema::FieldRec field;
  ast::u32 ordinal, declaration_token;
  std::optional<ast::QualType> enum_integer = std::nullopt;
  std::vector<Enclosing> enclosing{};
  ast::u64 offset = 0;  // Includes physical anonymous fields.
};
struct StructureCopyLimits {
  std::optional<ast::u32> const_member;
  std::optional<ast::u32> volatile_member;
  bool integer_parameter_shape = false;
  bool flexible = false;  // Includes containment through union arms, never through pointers.
};
// Supported scalar widths for typed structure calls and callbacks.
bool admitted_callback_integer(const ast::Interners& in, ast::QualType type);
bool admitted_record_parameter(ast::Interners& in, const ast::TFunction& function, ast::QualType type,
                               const StructureCopyLimits* record);
// Keep evaluated indices out of the runtime tree.
struct OffsetStep {
  ast::u32 at;
  ast::ConstId index = ast::ConstId::none;
};
enum class RecordMatch { different, compatible, unsupported };
struct LookupStructMember {
  std::function_ref<const StructureCopyLimits*(ast::QualType, bool)> complete_record;
  std::function_ref<RecordMatch(ast::QualType, ast::QualType)> compare;
  std::function_ref<std::optional<ast::NameId>(ast::QualType)> complete_struct_name;
  std::function_ref<void(ast::u32, ast::u32)> note_designator;
  const StructureCopyLimits* complete(ast::QualType type) const { return complete_record(type, false); }
  std::function_ref<std::expected<StructMember, IntExpressionProblem>(ast::QualType, ast::NameId, bool)> find;
  std::function_ref<std::expected<ast::Placed, IntExpressionProblem>(ast::QualType, bool, bool)> placement;
  std::function_ref<std::optional<ast::QualType>(ast::u32, std::optional<ast::QualType>)> layout_type;
  std::function_ref<std::expected<ast::u64, IntExpressionError>(
      ast::u32, ast::QualType, std::span<const OffsetStep>)> offset;
};

// N3096 §6.7.2.2. Fixed enumerators have a nominal type even inside
// their definition. The value retains its integer representation.
struct IntEnumerator {
  ast::ConstId value;
  ast::QualType type;
};
using LookupIntEnumerator = std::function_ref<std::optional<IntEnumerator>(ast::NameId, ast::u32)>;
struct EnumTag {
  ast::QualType type;
  ast::QualType underlying;
  bool fixed = false;
};
using LookupEnumTag = std::function_ref<std::optional<EnumTag>(ast::u32)>;

// The statement parser owns the per-slot history. A written store is
// not proof that the initialization dominates a subsequent read.
struct RecordStore {
  bool written = false;
  ast::u32 unconditional_at = 0;
};

struct RecordStoreContext {
  std::vector<RecordStore>* written;
  ast::u32 unconditional_at;
  ast::u32 first_local;
  std::optional<std::function_ref<bool(ast::u32)>> assigned = std::nullopt;
};

struct EnumCallResult {
  std::optional<ast::QualType> argument_integer;
  std::optional<ast::u32> distinct;
};
using LookupEnumCall = std::function_ref<EnumCallResult(ast::NameId, ast::QualType)>;

struct LiteralStorage {
  struct Record {
    ast::QualType type;
    ast::NodeId node;
    ast::ConstId constant;
  };
  std::function_ref<std::expected<Record, IntExpressionError>(ast::u32, ast::u32, bool)> record;
  using StaticInteger = std::function_ref<std::expected<ast::ConstId, IntExpressionError>(ScalarInitializerRange)>;
  std::optional<StaticInteger> static_integer;
  struct Slot {
    ast::QualType type;
    ast::ConstId constant = ast::ConstId::none;
    ast::u32 token = 0;
  };
  std::vector<Slot> slots{};
};

// An already checked static initializer owns this occurrence. Its
// expression is an lvalue, with no automatic slot or runtime store.
struct StaticLiteral {
  ast::u32 begin, end;
  ast::DeclRef object;
};

struct IntCallContext {
  // File-scope assertions need only the visible type and object names.
  std::optional<LookupReturnFunction> lookup = std::nullopt;
  std::optional<NoteFunctionUse> note_use = std::nullopt;
  std::span<const ast::LocalRec> locals = {};
  std::optional<std::function_ref<bool(ast::NameId)>> hidden = std::nullopt;
  std::optional<std::function_ref<std::optional<ast::u32>(ast::NameId)>> find_slot = std::nullopt;
  std::optional<LookupTypedef> lookup_typedef = std::nullopt;
  std::optional<LookupIntObject> lookup_object = std::nullopt;
  // Convert the complete initializer or return operand to the destination type.
  std::optional<ast::QualType> destination = std::nullopt;
  ast::Compatibility compatibility = ast::Compatibility::spec;
  std::optional<ReportWarning> warn = std::nullopt;
  std::optional<LookupStructMember> lookup_member = std::nullopt;
  std::optional<LookupIntEnumerator> lookup_enumerator = std::nullopt;
  bool enumerator_arguments_only = false;
  std::optional<ast::QualType> va_list_parameter = std::nullopt;
  std::optional<LookupEnumInteger> lookup_enum_integer = std::nullopt;
  std::optional<std::function_ref<std::optional<ast::QualType>(ast::u32)>> lookup_tag = std::nullopt;
  std::optional<LookupEnumTag> enum_tag = std::nullopt;
  std::optional<RecordStoreContext> record_store = std::nullopt;
  std::optional<std::function_ref<bool(ast::u32)>> assigned_slot = std::nullopt;
  bool returning_guard = false;
  std::optional<LookupEnumCall> enum_call = std::nullopt;
  std::optional<LookupEnumInteger> object_integer = std::nullopt;
  // Compound statements draft private object slots after locals. Publish
  // them only after a complete statement succeeds, never during lookup.
  LiteralStorage* pending_literals = nullptr;
  // Local enumerators can themselves hide a file-scope ordinary name.
  std::optional<LookupIntEnumerator> block_enumerator = std::nullopt;
  const StaticLiteral* static_literal = nullptr;
};

// A single pointer layer with a nominal, possibly qualified enum referent.
std::optional<ast::QualType> enum_pointee(const ast::Interners& in, ast::QualType type);

// A direct pointer to a nominal record may be passed without access to
// its pointee. It is not yet a general scalar expression operand.
bool record_pointer(const ast::Interners& in, ast::QualType type);
bool readable_record_pointer(const ast::LocalRec& local);
bool record_double_pointer(const ast::Interners& in, ast::QualType type);
// Result types supported for direct functions forwarding opaque record pointers.
bool admits_record_forwarding(const ast::Interners& in, ast::QualType result);
bool admitted_call_pointer(const ast::Interners& in, ast::QualType type);
// Automatic pointer slots also hold addresses of double elements.
// This does not extend prototype or file-scope object admission.
bool admitted_local_pointer(const ast::Interners& in, ast::QualType type);
// One past the full phase-5 run, including continued source tokens.
std::optional<ast::u32> ordinary_string_end(const pp::Region& region, ast::u32 at);
// Unqualified integer values shared by parameters, results and scalar locals.
bool admitted_integer_value(const ast::Interners& in, ast::QualType type);
// Ordinary integer storage can also carry const, but no volatile accesses.
bool admitted_integer_object(const ast::Interners& in, ast::QualType type);
// The same ordinary scalar types can designate local and file objects.
bool admitted_scalar_object(const ast::Interners& in, ast::QualType type);
// Array-to-pointer conversion adds one level even for an aliased element.
bool admitted_array_element(const ast::Interners& in, ast::QualType type);
bool modifiable_scalar(const ast::Interners& in, const IntExpression& object);

// Void expressions can be discarded or supply a void cast or conditional arm.
// A scalar condition requests a bool prvalue, including for an object pointer.
enum class ExpressionUse {
  integer_value, integer_constant, constant_prefix, scalar_condition, integer_call, discarded_operation, returned_value
};

// Analyze [begin, end) before region EOF. A constant prefix consumes just the
// expression, leaving its delimiter at begin + node width. Node widths and
// child positions are relative to their own first token. The result is a draft in builder,
// which uses the same interners as in. Failures carry region token indices.
std::expected<IntExpression, IntExpressionError> analyze_int_expression(
    ast::Interners& in, ast::Builder& builder, const ast::Target& target,
    const pp::Region& region, ast::u32 begin, ast::u32 end, std::optional<ResolveIntLocal> resolve = std::nullopt,
    const IntCallContext* calls = nullptr, ExpressionUse use = ExpressionUse::integer_value);

// Consume a complete operation or direct call up to the enclosing comma or end.
// Both next and diagnostics are region token indices.
struct CommaOperand {
  IntExpression expression;
  ast::u32 next;
};
std::expected<CommaOperand, IntExpressionError> analyze_comma_operand(
    ast::Interners& in, ast::Builder& builder, const ast::Target& target,
    const pp::Region& region, ast::u32 begin, ast::u32 end, ResolveIntLocal resolve,
    const IntCallContext& calls, ExpressionUse use);

// Check a typed integer constant before conversion to size_t.
enum class ArrayBoundProblem { nonpositive, too_large };
std::expected<ast::u64, ArrayBoundProblem> fixed_array_count(
    const ast::Interners& in, const ast::Target& target, ast::Compatibility mode,
    ast::ConstId bound, ast::u64 element_bytes);

// Check and evaluate a draft integer operand without consuming its enclosing expression.
std::expected<ast::ConstId, sema::PredicateError> checked_integer_operand(
    ast::Interners& in, const ast::Target& target, ast::Compatibility mode,
    ast::Builder& builder, IntExpression value, ast::Loc begin);

// Convert a checked integer constant expression to its destination before
// evaluation. The location is the first token of the expression in its TU.
std::expected<ast::ConstId, sema::PredicateError> integer_constant_value(
    ast::Interners& in, const ast::Target& target, ast::Compatibility compatibility,
    ast::Builder& builder, IntExpression expression, ast::QualType destination, ast::Loc begin);

// Initialization, assignment, prototype arguments and returns all convert
// to the unqualified destination type, including bool normalization.
ast::NodeId integer_store_value(const ast::Interners& in, ast::Builder& builder, IntExpression value,
                                ast::QualType destination);

IntExpression int_local_designator(ast::Builder& builder, ast::QualType int_type, ast::u32 index, ast::u32 width = 1);

// Convert an admitted integer expression to a prvalue of the given type, preserving its span.
ast::NodeId convert_int_expression(ast::Builder& builder, IntExpression from, ast::QualType to);

// N3096 §§6.3.2.1–2. Apply lvalue conversion before discarding the value.
ast::NodeId discard_expression(ast::Interners& in, ast::Builder& builder, IntExpression value);

// Test a value in its own width before any conversion to the C result type.
ast::NodeId scalar_truth_value(ast::Builder& builder, IntExpression from, ast::QualType bool_type);

}  // namespace ycxx::c23
