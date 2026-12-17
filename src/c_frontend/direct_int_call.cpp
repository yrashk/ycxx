module ycxx.c23.direct_int_call;

import std;
import ycxx.ast;
import ycxx.lex;
import ycxx.pp;

namespace ycxx::c23 {

std::expected<ast::NodeId, DirectIntCallError> analyze_direct_int_call(
    ast::Interners& in, ast::Builder& builder, const ast::Target& target, ast::NameId name,
    const ast::DeclSema& declaration, const pp::Region& region, ast::u32 begin, ast::u32 end,
    std::optional<ResolveIntLocal> resolve, std::optional<ResolveIntLocal> resolve_address) {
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
  const IntCallContext calls{lookup, std::nullopt, resolve_address, {}, hidden};
  // This entry point requires a single call, even if a larger expression is valid.
  u32 depth = 1;
  u32 stop = begin + 2;
  while (stop < end && depth) {
    if (kind(stop) == l_paren) ++depth;
    if (kind(stop) == r_paren) --depth;
    ++stop;
  }
  return builder.try_append([&]() -> std::expected<ast::NodeId, DirectIntCallError> {
    const auto result = analyze_int_expression(in, builder, target, region, begin, stop, resolve, &calls);
    if (!result) return failure(result.error().call.value_or(unsupported_argument), result.error().token);
    if (stop != end) return failure(unexpected_token_after_call, stop);
    return result->node;
  });
}

}  // namespace ycxx::c23
