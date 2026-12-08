// C23 int-returning bodies with initialized int locals, simple control flow and direct pointer reads.
export module ycxx.c23.int_return_body;

import std;
import ycxx.ast;
import ycxx.c23.direct_int_call;
import ycxx.c23.direct_prototype;
import ycxx.c23.int_expression;
import ycxx.pp;

export namespace ycxx::c23 {

enum class IntReturnBodyProblem {
  expected_compound_statement,
  body_too_large,
  unsupported_function_type,
  unsupported_parameter_type,
  unnamed_parameter,
  unsupported_local_declarator,
  duplicate_local_name,
  missing_local_initializer,
  unsupported_local_initializer,
  self_initializer,
  unsupported_statement,
  missing_return_value,
  expected_semicolon,
  expected_close_brace,
  unexpected_token_after_body,
  expected_if_open_paren,
  expected_if_close_paren,
  unsupported_pointer_parameter,
  missing_indirection_operand,
  unsupported_indirection,
  indirection_requires_pointer,
  expected_while_open_paren,
  expected_while_close_paren,
  unsupported_while_body,
  unsupported_while_assignment_target,
  expected_while_assignment,
  missing_assignment_value,
};

struct IntReturnBodyError {
  ast::u32 token;
  std::variant<IntReturnBodyProblem, IntExpressionProblem, DirectIntCallProblem> problem;
};

using LookupReturnFunction = std::function_ref<const ast::DeclSema*(ast::NameId)>;

// The translation unit checks calls against definitions after all declarations.
using NoteFunctionUse = std::function_ref<void(ast::NameId, ast::u32, ast::Linkage)>;

// Parameter name offsets in the prototype must refer to identifiers in this region.
// [begin, end) encloses the body before region EOF. The resolver sees declarations in
// scope at the body. Errors identify a region token. The caller supplies its frame arena.
std::expected<ast::BodySema, IntReturnBodyError> analyze_int_return_body(
    ast::Interners& in, const ast::Target& target, const DirectPrototype& prototype,
    const pp::Region& region, ast::u32 begin, ast::u32 end, std::pmr::memory_resource* arena,
    LookupReturnFunction lookup, std::optional<NoteFunctionUse> note_function_use = std::nullopt);

}  // namespace ycxx::c23
