module ycxx.c23.direct_int_call;

import std;
import ycxx.ast;
import ycxx.lex;
import ycxx.pp;

namespace ycxx::c23 {

std::expected<ast::NodeId, DirectIntCallError> analyze_direct_int_call(
    ast::Interners& in, ast::Builder& builder, const ast::Target& target, ast::NameId name,
    const ast::DeclSema& declaration, const pp::Region& region, ast::u32 begin, ast::u32 end,
    std::optional<ResolveIntLocal> resolve) {
  using ast::u32;
  using enum lex::Tk;
  using enum DirectIntCallProblem;

  const u32 eof_at = region.tokens.empty() ? 0 : u32(region.tokens.size() - 1);
  if (region.tokens.empty() || begin > end || end > eof_at)
    return std::unexpected(DirectIntCallError{std::min(begin, eof_at), invalid_range});
  auto kind = [&](u32 token) { return token < end ? region.tokens[token].kind : eof; };
  auto failure = [](DirectIntCallProblem problem, u32 token) {
    return std::unexpected(DirectIntCallError{token, problem});
  };

  if (kind(begin) != identifier) return failure(unsupported_designator, begin);
  if (declaration.entity == ast::EntityId::none || region.name(region.tokens[begin]) != in.names.spelling(name))
    return failure(unresolved_function, begin);
  if (kind(begin + 1) != l_paren) return failure(expected_open_paren, begin + 1);

  const auto lookup = [&](ast::NameId id) { return id == name ? &declaration : nullptr; };
  const auto hidden = [](ast::NameId) { return false; };
  const IntCallContext calls{lookup, std::nullopt, {}, hidden};
  const auto result = builder.try_append([&] {
    return analyze_int_expression(in, builder, target, region, begin, end, resolve, &calls,
                                  ExpressionUse::integer_call);
  });
  if (!result) {
    const auto& error = result.error();
    if (error.call) return failure(*error.call, error.token);
    return std::unexpected(DirectIntCallError{error.token, unsupported_argument, error.problem});
  }
  return result->node;
}

}  // namespace ycxx::c23
