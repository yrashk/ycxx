module ycxx.c23.direct_int_call;

import std;
import ycxx.ast;
import ycxx.pp;

namespace ycxx::c23 {

std::expected<ast::NodeId, DirectIntCallError> analyze_direct_int_call(
    ast::Interners& in, ast::Builder& builder, const ast::Target& target, ast::NameId name,
    const ast::DeclSema& declaration, const pp::Region& region, ast::u32 begin, ast::u32 end,
    std::optional<ResolveIntLocal> resolve,
    std::optional<LookupIntEnumerator> lookup_enumerator) {
  using ast::u32;
  using enum DirectIntCallProblem;

  const u32 eof_at = region.tokens.empty() ? 0 : u32(region.tokens.size() - 1);
  if (region.tokens.empty() || begin > end || end > eof_at)
    return std::unexpected(DirectIntCallError{std::min(begin, eof_at), invalid_range});
  auto failure = [](DirectIntCallProblem problem, u32 token) {
    return std::unexpected(DirectIntCallError{token, problem});
  };

  const auto lookup = [&](ast::NameId id) { return id == name ? &declaration : nullptr; };
  const auto hidden = [](ast::NameId) { return false; };
  IntCallContext calls{lookup, std::nullopt, {}, hidden};
  calls.lookup_enumerator = lookup_enumerator;
  calls.enumerator_arguments_only = true;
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
