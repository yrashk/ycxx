// C23 direct int-returning calls with plain int and automatic int address arguments.
export module ycxx.c23.direct_int_call;

import std;
import ycxx.ast;
import ycxx.c23.int_expression;
import ycxx.pp;

export namespace ycxx::c23 {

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
  invalid_integer_constant,
  wrong_argument_count,
  unexpected_token_after_call,
};

struct DirectIntCallError {
  ast::u32 token;
  DirectIntCallProblem problem;
};

// The caller supplies a resolved, interned declaration for the ordinary name at `begin`.
// If supplied, the resolver admits only initialized, nonvolatile plain int body slots.
// The address resolver specifically identifies completed automatic int local declarations.
// Analyze all of [begin, end) before region EOF and return a draft in the caller's builder.
// This normalization is for ordinary C bodies with no C++ unwind cleanup.
std::expected<ast::NodeId, DirectIntCallError> analyze_direct_int_call(
    ast::Interners& in, ast::Builder& builder, const ast::Target& target, ast::NameId name,
    const ast::DeclSema& declaration, const pp::Region& region, ast::u32 begin, ast::u32 end,
    std::optional<ResolveIntLocal> resolve = std::nullopt,
    std::optional<ResolveIntLocal> resolve_address = std::nullopt);

}  // namespace ycxx::c23
