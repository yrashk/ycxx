module ycxx.c23.direct_int_call;

import std;
import ycxx.ast;
import ycxx.lex;
import ycxx.pp;
import ycxx.sema.integer_literal;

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

  const auto type = in.canonical(declaration.type);
  if (declaration.kind != ast::DeclKind::function ||
      (declaration.linkage != ast::Linkage::internal && declaration.linkage != ast::Linkage::external) ||
      !in.types.is<ast::TFunction>(type))
    return failure(unsupported_prototype, begin);
  const auto fn = in.types.get<ast::TFunction>(type);
  const auto int_type = ast::builtin(in, ast::Builtin::int_);
  const auto int_pointer = ast::pointer_to(in, int_type);
  const auto const_int_pointer = ast::pointer_to(in, ast::with_cv(int_type, ast::Cv::const_));
  const auto params = in.seqs.elements(fn.params);
  if (fn.linkage != ast::LangLinkage::c || fn.variadic || fn.cv != ast::Cv::none || fn.ref != ast::RefQual::none ||
      fn.noexcept_ != ast::bool_value(in, false) || fn.ret != int_type ||
      !std::ranges::all_of(params, [&](ast::QualType p) {
        return p == int_type || p == int_pointer || p == const_int_pointer;
      }))
    return failure(unsupported_prototype, begin);

  // Arity and the unqualified parameter types constrain the arguments (N3096
  // §6.5.2.2/2,6, N3220 §6.5.3.3/2,6).
  struct Argument {
    u32 token;
    std::optional<u32> local;
    bool address;
  };
  std::vector<Argument> parsed_arguments;
  u32 pos = begin + 2;
  if (kind(pos) != r_paren) {
    for (;;) {
      if (kind(pos) == eof) return failure(expected_close_paren, pos);
      if (kind(pos) == comma || kind(pos) == r_paren) return failure(expected_argument, pos);
      const u32 argument_at = pos;
      const auto token_kind = kind(pos);
      const bool address = token_kind == amp;
      if (!address && token_kind != int_lit && (token_kind != identifier || !resolve))
        return failure(unsupported_argument, pos);
      if (parsed_arguments.size() == params.size()) return failure(wrong_argument_count, pos);
      const bool pointer_parameter = params[parsed_arguments.size()] != int_type;
      if (!address && pointer_parameter) return failure(pointer_argument_requires_address, pos);
      if (address && !pointer_parameter) return failure(incompatible_address_argument, pos);
      std::optional<u32> local;
      if (address) {
        ++pos;
        if (kind(pos) != identifier || !resolve_address) return failure(unsupported_address_operand, pos);
        const auto slot = (*resolve_address)(in.names.intern(region.name(region.tokens[pos])));
        if (!slot) return failure(unsupported_address_operand, pos);
        local = *slot;
      } else if (token_kind == identifier) {
        const auto& token = region.tokens[pos];
        const auto slot = (*resolve)(in.names.intern(region.name(token)));
        if (!slot) return failure(unsupported_argument, pos);
        local = *slot;
      } else {
        const auto& literal = region.literal(region.tokens[pos]);
        if (literal.bad) return failure(invalid_integer_constant, pos);
        // An unsuffixed integer constant has type int if it fits (N3096 §6.4.4.1/6,
        // N3220 §6.4.4.2/6).
        const auto candidates = sema::ordinary_integer_candidates(literal.int_suffix, literal.base == 10);
        if (literal.int_suffix != lex::IntSuffix::none || literal.ud_suffix != lex::no_name || literal.overflow ||
            sema::select_integer_literal_type(target, candidates, literal.value) != ast::Builtin::int_)
          return failure(unsupported_argument, pos);
      }
      parsed_arguments.push_back({argument_at, local, address});
      ++pos;
      if (kind(pos) == r_paren) break;
      if (kind(pos) == eof) return failure(expected_close_paren, pos);
      if (kind(pos) != comma) return failure(unsupported_argument, pos);
      ++pos;
    }
  }
  if (parsed_arguments.size() != params.size()) return failure(wrong_argument_count, pos);
  if (++pos != end) return failure(unexpected_token_after_call, pos);

  const ast::ExprInfo integer_value{int_type, ast::ValueCategory::prvalue, 0};
  std::vector<ast::Child> arguments;
  arguments.reserve(parsed_arguments.size());
  for (const auto& argument : parsed_arguments) {
    ast::NodeId value;
    if (argument.local) {
      const auto object = int_local_designator(builder, int_type, *argument.local);
      if (argument.address) {
        // Address formation uses the original local lvalue (N3096 §6.5.3.2/3,
        // N3220 §6.5.4.2/3). The formal can add const to the pointed-to type
        // (both drafts §6.3.2.3/2).
        using enum ast::ValueCategory;
        value = builder.add(ast::Unary{{int_pointer, prvalue, 0}, ast::UnaryOp::address_of, {object.node, 1}}, 2);
        if (params[arguments.size()] == const_int_pointer)
          value = builder.add(ast::ImplicitConversion{{const_int_pointer, prvalue, 0},
              ast::ConversionKind::qualification, ast::EntityId::none, {value, 0}}, 2);
      } else {
        // Reading the object applies lvalue conversion (both drafts §6.3.2.1/2).
        value = convert_int_expression(builder, object, int_type);
      }
    } else {
      const auto& literal = region.literal(region.tokens[argument.token]);
      const auto constant = ast::int_value(in, target, int_type, ast::Bits128{literal.value, 0});
      value = builder.add(ast::Literal{integer_value, constant}, 1);
    }
    arguments.push_back({value, argument.token - begin});
  }

  // Normalize the named designator using the shared addressable function form only
  // inside its function-to-pointer conversion (N3096 and N3220 §6.3.2.1/4).
  // Keep the written name as a declaration reference for source navigation.
  const auto designator = builder.add(ast::DeclRef{{type, ast::ValueCategory::lvalue, 0}, declaration.entity}, 1);
  const auto pointer = ast::pointer_to(in, type);
  const auto callee = builder.add(ast::ImplicitConversion{{pointer, ast::ValueCategory::prvalue, 0},
      ast::ConversionKind::function_to_pointer, ast::EntityId::none, {designator, 0}}, 1);

  // Naming the function, forming a live local's address, evaluating a literal and
  // reading initialized nonvolatile int objects have no side effects and cannot trap.
  // The shared Call's operand order is valid here (N3096 §6.5.2.2/8, N3220 §6.5.3.3/8),
  // with all values ready before the body.
  return builder.add(ast::Call{integer_value, declaration.entity, {callee, 0}, builder.list(arguments)}, pos - begin);
}

}  // namespace ycxx::c23
