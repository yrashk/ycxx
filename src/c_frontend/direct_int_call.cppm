// C23 standalone direct integer calls.
export module ycxx.c23.direct_int_call;

import std;
import ycxx.ast;
export import ycxx.c23.int_expression;
import ycxx.pp;

export namespace ycxx::c23 {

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
