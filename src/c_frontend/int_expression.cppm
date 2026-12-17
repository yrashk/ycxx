// Ordinary C23 integer constants, plain-int local operands, and integer arithmetic.
export module ycxx.c23.int_expression;

import std;
import ycxx.ast;
import ycxx.pp;

export namespace ycxx::c23 {

enum class IntExpressionProblem {
  invalid_range,
  expected_expression,
  expected_close_paren,
  unsupported_token,
  unsupported_unary_operator,
  unsupported_infix_operator,
  unsupported_literal_type,
  unresolved_identifier,
  unsupported_identifier_operand,
  unsupported_nested_call,
  invalid_integer_constant,
  unsupported_integer_constant,
  invalid_character_constant,
  unsupported_character_prefix,
  unsupported_multicharacter_constant,
  unsupported_character_code_unit,
  unsupported_character_spelling,
  nested_too_deeply,
};

struct IntExpressionError {
  ast::u32 token;
  IntExpressionProblem problem;
};

struct IntExpression {
  ast::NodeId node;
  ast::QualType type;
  ast::ValueCategory category = ast::ValueCategory::prvalue;
};

// Resolve a name to the body slot of a scoped plain int object.
using ResolveIntLocal = std::function_ref<std::expected<ast::u32, IntExpressionProblem>(ast::NameId)>;

// Analyze the whole [begin, end) expression, before the region's EOF. Node widths and
// child positions are relative to their own first token. The result is a draft in builder,
// which uses the same interners as in. Failures carry region token indices.
std::expected<IntExpression, IntExpressionError> analyze_int_expression(
    ast::Interners& in, ast::Builder& builder, const ast::Target& target,
    const pp::Region& region, ast::u32 begin, ast::u32 end, std::optional<ResolveIntLocal> resolve = std::nullopt);

IntExpression int_local_designator(ast::Builder& builder, ast::QualType int_type, ast::u32 index);

// Convert an admitted integer expression to a prvalue of the given type, preserving its span.
ast::NodeId convert_int_expression(ast::Builder& builder, IntExpression from, ast::QualType to);

// Test a value in its own width before any conversion to the C result type.
ast::NodeId int_truth_value(ast::Builder& builder, IntExpression from, ast::QualType bool_type);

}  // namespace ycxx::c23
