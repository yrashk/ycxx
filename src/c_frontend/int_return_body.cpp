module ycxx.c23.int_return_body;

import std;
import ycxx.ast;
import ycxx.c23.builtin_specifiers;
import ycxx.c23.direct_int_call;
import ycxx.c23.direct_prototype;
import ycxx.c23.int_expression;
import ycxx.lex;
import ycxx.pp;
import ycxx.sema;
import ycxx.sema.binary_operator;
import ycxx.sema.integer_literal;
import ycxx.stack;

namespace ycxx::c23 {

std::expected<ast::BodySema, IntReturnBodyError> analyze_int_return_body(
    ast::Interners& in, const ast::Target& target, const DirectPrototype& prototype,
    const pp::Region& region, ast::u32 begin, ast::u32 end, std::pmr::memory_resource* arena,
    LookupReturnFunction lookup, std::optional<NoteFunctionUse> note_function_use,
    std::optional<LookupTypedef> lookup_typedef) {
  using enum lex::Tk;
  using enum IntReturnBodyProblem;
  using ast::u32;

  const u32 eof_at = region.tokens.empty() ? 0 : u32(region.tokens.size() - 1);
  if (region.tokens.empty() || begin > end || end > eof_at)
    return std::unexpected(IntReturnBodyError{std::min(begin, eof_at), expected_compound_statement});
  const auto success = []<typename T> (T value) { return std::expected<T, IntReturnBodyError>(value); };
  const auto tokens = std::span(region.tokens).subspan(begin, end - begin);
  auto kind = [&](u32 offset) { return offset < tokens.size() ? tokens[offset].kind : eof; };
  auto failure = [&](IntReturnBodyProblem problem, u32 offset) {
    return std::unexpected(IntReturnBodyError{begin + std::min(offset, end - begin), problem});
  };

  if (kind(0) != l_brace) return failure(expected_compound_statement, 0);
  // A fresh Builder has a 24-bit draft index for nodes and sequences together.
  // Reserve eight entries per token: even a comparison needs at most two reads,
  // two promotions, a predicate and its int conversion. The braces cover the
  // compound, statement list and body metadata. A depth bound alone cannot
  // protect the index from a wide, balanced expression (#4071).
  // A single shared ValueInit per partially initialized array covers its
  // entire omitted tail. Bound expanded edges separately across the body.
  constexpr u32 max_array_elements = 4096;
  constexpr auto max_body_tokens = ast::max_node_index / 8;
  if (tokens.size() > max_body_tokens) return failure(body_too_large, max_body_tokens);
  const auto function_type = in.canonical(prototype.function_type);
  if (!in.types.is<ast::TFunction>(function_type)) return failure(unsupported_function_type, 0);
  const auto function = in.types.get<ast::TFunction>(function_type);
  const auto params = in.seqs.elements(function.params);
  const bool returns_void = ast::is_void(in, function.ret);
  if (function.linkage != ast::LangLinkage::c || function.variadic ||
      params.size() != prototype.parameters.size() ||
      (!returns_void && !admitted_call_integer(in, ast::without_cv(function.ret))))
    return failure(unsupported_function_type, 0);
  const auto int_type = ast::builtin(in, ast::Builtin::int_);
  std::vector<ast::LocalRec> locals;
  locals.reserve(params.size());
  // Keep the ordered ABI slots independent of the
  // lookup index so reads and redeclarations need no scan of earlier declarations.
  std::unordered_map<ast::NameId, u32> slots;
  slots.reserve(params.size());
  // Parameter objects retain top-level const even though the function
  // type and the result of an lvalue conversion omit it (N3096 §§6.3.2.1/2,
  // 6.7.6.3/14, N3220 §§6.3.2.1/2, 6.7.7.4/14). Stores check the slot type.
  const auto integer_parameter = [&](ast::QualType type) {
    return sema::Sema::cv_within(ast::cv_of(type), ast::Cv::const_) &&
           admitted_call_integer(in, ast::without_cv(type));
  };
  for (const auto& param : prototype.parameters) {
    const auto type = in.canonical(param.object_type);
    if (!integer_parameter(type) && !admitted_call_pointer(in, type)) {
      const auto problem = ast::is_pointer(in, type) ? unsupported_pointer_parameter : unsupported_parameter_type;
      return std::unexpected(IntReturnBodyError{param.begin, problem});
    }
    if (!param.name) return std::unexpected(IntReturnBodyError{param.end, unnamed_parameter});
    const auto name = in.names.intern(region.name(region.tokens[*param.name]));
    // Shared IR generation initializes the first body locals from the value parameters in order.
    slots.emplace(name, u32(locals.size()));
    locals.push_back({name, type, ast::EntityId::none, ast::NodeId::none, sema::local_flag::parameter});
  }

  ast::Builder builder(in, arena);
  const auto name_at = [&](u32 offset) {
    return in.names.intern(region.name(tokens[offset]));
  };
  const auto find_local = [&](ast::NameId name) -> std::optional<u32> {
    const auto slot = slots.find(name);
    if (slot == slots.end()) return std::nullopt;
    return slot->second;
  };
  // N3096 §§6.8.2 and 6.8.6.4 (N3220 §§6.8.3 and 6.8.7.5).
  // Keep the object's width and qualifiers until a value is requested.
  // Parameter and return ABI restrictions are checked separately.
  const auto local_integer = [&](ast::QualType type) {
    return sema::Sema::cv_within(ast::cv_of(type), ast::Cv::const_) &&
           modifiable_local_integer(in, ast::without_cv(type));
  };
  const auto resolve = [&](ast::NameId operand) -> std::expected<u32, IntExpressionProblem> {
    if (const auto index = find_local(operand)) {
      const auto type = locals[*index].type;
      if (*index < params.size() ? integer_parameter(type) : local_integer(type)) return *index;
      return std::unexpected(IntExpressionProblem::unsupported_identifier_operand);
    }
    if (lookup(operand)) return std::unexpected(IntExpressionProblem::unsupported_identifier_operand);
    return std::unexpected(IntExpressionProblem::unresolved_identifier);
  };
  const auto resolve_address = [&](ast::NameId operand) -> std::expected<u32, IntExpressionProblem> {
    auto index = resolve(operand);
    // A body local gains its declaration only after its initializer is checked.
    // Parameter slots have no such declaration in this subset.
    if (index && (locals[*index].type != int_type || locals[*index].decl == ast::NodeId::none))
      return std::unexpected(IntExpressionProblem::unsupported_identifier_operand);
    return index;
  };
  const auto hidden = [&](ast::NameId name) { return find_local(name).has_value(); };
  const auto visible_typedef = [&](u32 token) -> std::optional<ast::QualType> {
    // Parameters and in-scope locals hide file-scope typedefs, including
    // within their own initializers (both drafts §§6.2.1/4,7, 6.2.3/1).
    if (!lookup_typedef || hidden(name_at(token - begin))) return std::nullopt;
    return (*lookup_typedef)(token);
  };
  // A declaration may relocate locals. Borrow the current span only for
  // the duration of one expression.
  const auto call_context = [&] {
    return IntCallContext{lookup, note_function_use, ResolveIntLocal{resolve_address}, locals, hidden, find_local,
                          LookupTypedef{visible_typedef}};
  };
  const auto expression_error = [](IntExpressionError error) {
    if (error.call) return IntReturnBodyError{error.token, *error.call};
    return IntReturnBodyError{error.token, error.problem};
  };
  // The parameter names share the outer block. Each inner block records only
  // the bindings it shadows. Slot identities survive scope exit in BodySema.
  struct Scope {
    u32 first;
    bool nested;
    std::vector<std::pair<ast::NameId, std::optional<u32>>> previous;
  };
  u32 active_locals = 0;
  const auto leave_scope = [&](const Scope& scope) {
    active_locals -= u32(scope.previous.size());
    for (const auto& [name, previous] : scope.previous) {
      if (previous) slots.at(name) = *previous;
      else slots.erase(name);
    }
  };
  const auto starts_declaration = [&](u32 at) {
    return kind(at) == kw_int || kind(at) == kw_long || kind(at) == kw_signed || kind(at) == kw_unsigned ||
           kind(at) == kw_char || kind(at) == kw_short || kind(at) == kw_bool || kind(at) == kw_const;
  };
  u32 remaining_elements = max_array_elements;
  // A single token can generate a literal node per decoded byte.
  auto remaining_string_nodes = ast::max_node_index - 8 * tokens.size();
  struct Initializer {
    ast::QualType type;
    ast::NodeId node;
    u32 at;
  };
  const auto array_initializer = [&](ast::NameId name, ast::QualType element, u32& pos)
      -> std::expected<Initializer, IntReturnBodyError> {
    // Only explicit positive literal bounds and inferred bounds (N3096
    // §§6.7.6.2, 6.7.10). Check the target and expansion budget before
    // materializing elements, including a large unwritten tail.
    ++pos;
    const auto fits = [&](ast::u64 count) {
      return count && count <= remaining_elements &&
             ast::array_size_fits(target[*ast::builtin_of(in, element)].size, count, ast::ptrdiff_max_bytes(target));
    };
    u32 count = 0;
    if (kind(pos) != r_square) {
      if (kind(pos) != int_lit) return failure(unsupported_local_declarator, pos);
      const auto& literal = region.literal(tokens[pos]);
      if (literal.bad || literal.ud_suffix != lex::no_name || !sema::select_integer_literal_type(target, literal) ||
          !fits(literal.value))
        return failure(unsupported_local_declarator, pos);
      count = u32(literal.value);
      ++pos;
      if (kind(pos) != r_square) return failure(unsupported_local_declarator, pos);
    }
    ++pos;
    if (kind(pos) == semi || kind(pos) == comma || kind(pos) == eof || kind(pos) == r_brace)
      return failure(missing_local_initializer, pos);
    if (kind(pos) != equal) return failure(unsupported_local_declarator, pos);
    const u32 init = ++pos;
    // N3096 §§6.7.10/12, 6.3.1.3. Convert as for assignment to the
    // unqualified value type (including modulo conversion to unsigned
    // char). Keep qualifiers on the array element through decay and reads.
    const auto value_type = ast::without_cv(element);
    std::vector<ast::Child> elements;
    const bool braced = kind(pos) == l_brace;
    const auto finish = [&](u32 tail_at) -> std::expected<Initializer, IntReturnBodyError> {
      if (!count) count = u32(elements.size());
      if (!count) return failure(unsupported_local_initializer, pos);
      remaining_elements -= count;
      const auto type = sema::Types(in, target).array(element, count);
      if (elements.size() < count) {
        const auto zero = builder.add(ast::ValueInit{{value_type, ast::ValueCategory::prvalue, 0}}, 1);
        elements.resize(count, ast::Child{zero, tail_at});
      }
      if (braced) {
        if (kind(pos) != r_brace) return failure(unsupported_local_initializer, pos);
        ++pos;
      }
      const auto list = builder.add(ast::InitList{{type, ast::ValueCategory::prvalue, 0}, builder.list(elements)}, pos - init);
      return Initializer{type, list, init};
    };
    if (braced) ++pos;
    if (kind(pos) == string_lit) {
      // N3096 §6.7.10. Initialize independent elements from the decoded
      // run, including embedded zeros. An exact fit omits only the final
      // null, unlike C++ [dcl.init.string].
      const auto start = pos;
      if (value_type != ast::builtin(in, ast::Builtin::char_) || !ordinary_string_literal(region, begin + pos))
        return failure(unsupported_local_initializer, pos);
      const auto& units = region.literal(tokens[pos]).units;
      const auto length = units.size();
      if (count && length > count) return failure(unsupported_local_initializer, pos);
      if (!count && !fits(length + 1)) return failure(unsupported_local_declarator, pos);
      const bool terminate = !count || length < count;
      if (length + terminate > remaining_string_nodes) return failure(body_too_large, pos);
      remaining_string_nodes -= length + terminate;
      ++pos;
      while (kind(pos) == string_lit && (tokens[pos].flags & lex::tok_flag::continued)) ++pos;
      const auto append = [&](u32 unit) {
        const auto byte = sema::integer_literal_node(in, target, ast::Builtin::char_, unit);
        elements.push_back({builder.add(byte, pos - start), start - init});
      };
      for (auto unit : units) append(unit);
      if (terminate) append(0);
      if (braced && kind(pos) == comma) ++pos;
      return finish(start - init);
    }
    if (!braced) return failure(unsupported_local_initializer, pos);
    while (kind(pos) != r_brace) {
      if (count && elements.size() == count) return failure(unsupported_local_initializer, pos);
      if (!fits(elements.size() + 1)) return failure(unsupported_local_declarator, pos);
      // Restrict each expression to one literal and an optional unary
      // operator. No evaluation order is observable in this shared InitList.
      const u32 start = pos;
      if (sema::arithmetic_prefix_operator(kind(pos))) ++pos;
      if (kind(pos) == identifier && name_at(pos) == name) return failure(self_initializer, pos);
      if (kind(pos) != int_lit && kind(pos) != char_lit) return failure(unsupported_local_initializer, pos);
      ++pos;
      const auto value = analyze_int_expression(in, builder, target, region, begin + start, begin + pos);
      if (!value) return std::unexpected(expression_error(value.error()));
      elements.push_back({convert_int_expression(builder, *value, value_type), start - init});
      if (kind(pos) == r_brace) break;
      if (kind(pos) != comma) return failure(unsupported_local_initializer, pos);
      ++pos;
    }
    return finish(pos - init);
  };
  const auto scalar_initializer = [&](ast::NameId name, ast::QualType type, u32& pos)
      -> std::expected<Initializer, IntReturnBodyError> {
    if (kind(pos) == semi || kind(pos) == comma || kind(pos) == eof || kind(pos) == r_brace)
      return failure(missing_local_initializer, pos);
    if (kind(pos) != equal) return failure(unsupported_local_declarator, pos);
    const u32 init = ++pos;
    // Only an outer comma separates declarators. A conditional's middle
    // operand is an expression even without parentheses (N3096 §6.5.15).
    u32 depth = 0, questions = 0;
    while (kind(pos) != semi && kind(pos) != eof && kind(pos) != r_brace) {
      if (!depth && !questions && kind(pos) == comma) break;
      if (kind(pos) == l_paren || kind(pos) == l_square) ++depth;
      if ((kind(pos) == r_paren || kind(pos) == r_square) && depth) --depth;
      if (!depth && kind(pos) == question) ++questions;
      if (!depth && questions && kind(pos) == colon) --questions;
      ++pos;
    }
    if (pos == init) return failure(missing_local_initializer, init);
    if (kind(pos) != semi && kind(pos) != comma) return failure(expected_semicolon, pos);

    if (ast::is_pointer(in, type)) {
      // N3096 §§6.2.1/7, 6.3.2.1, 6.5.16.1. Copy the value into a new
      // automatic object. The pointer's own qualifiers do not propagate
      // through the read, but the pointed-to qualifiers must be preserved.
      if (kind(init) != identifier || pos != init + 1) return failure(unsupported_local_initializer, init);
      const auto source = find_local(name_at(init));
      if (!source || !ast::is_pointer(in, locals[*source].type)) return failure(unsupported_local_initializer, init);
      if (*source >= params.size() && locals[*source].decl == ast::NodeId::none) return failure(self_initializer, init);
      const auto from = ast::without_cv(locals[*source].type);
      const auto to = ast::without_cv(type);
      const auto src = ast::pointee_of(in, from);
      const auto dst = ast::pointee_of(in, to);
      if (ast::without_cv(src) != ast::without_cv(dst) || !sema::Sema::cv_within(ast::cv_of(src), ast::cv_of(dst)))
        return failure(unsupported_local_initializer, init);
      const auto object = int_local_designator(builder, locals[*source].type, *source);
      auto value = builder.add(ast::builtin_conversion(object.node, ast::ConversionKind::lvalue_to_rvalue, from), 1);
      if (from != to) value = builder.add(ast::builtin_conversion(value, ast::ConversionKind::qualification, to), 1);
      return Initializer{type, value, init};
    }

    bool self = false;
    const auto read = [&](ast::NameId operand) -> std::expected<u32, IntExpressionProblem> {
      if (operand == name) {
        self = true;
        return std::unexpected(IntExpressionProblem::unsupported_identifier_operand);
      }
      return resolve(operand);
    };
    const auto calls = call_context();
    const auto value = analyze_int_expression(in, builder, target, region, begin + init, begin + pos,
                                              ResolveIntLocal{read}, &calls);
    if (!value) {
      const auto error = value.error();
      if (self) return failure(self_initializer, error.token - begin);
      if (!error.call && (error.problem == IntExpressionProblem::unresolved_identifier ||
                          error.problem == IntExpressionProblem::unsupported_identifier_operand))
        return failure(unsupported_local_initializer, error.token - begin);
      return std::unexpected(expression_error(error));
    }
    // Each initializer is a full expression, converted as for assignment
    // (N3096 §§6.7.10/12, 6.8/3–5). The shared LocalVar runs on every entry.
    return Initializer{type, integer_store_value(in, builder, *value, type), init};
  };
  const auto declaration = [&](u32 at, Scope& scope)
      -> std::expected<std::pair<ast::NodeId, u32>, IntReturnBodyError> {
    BuiltinSpecifiers specs;
    u32 pos = at;
    while (specs.add(kind(pos), pos)) ++pos;
    const auto resolved = specs.resolve(in);
    if (!resolved) return failure(unsupported_local_declarator, resolved.error().token);
    if (!*resolved) return failure(unsupported_local_declarator, at);
    std::vector<ast::Child> vars;
    while (true) {
      const u32 first = vars.empty() ? at : pos;
      auto type = **resolved;
      const bool pointer = kind(pos) == star;
      if (pointer) {
        if (!admitted_array_element(in, type)) return failure(unsupported_local_declarator, pos);
        ++pos;
        const auto cv = kind(pos) == kw_const ? ast::Cv::const_ : ast::Cv::none;
        while (kind(pos) == kw_const) ++pos;
        type = ast::pointer_to(in, type, cv);
      }
      if (kind(pos) != identifier) return failure(unsupported_local_declarator, pos);
      const auto name = name_at(pos);
      const auto prior = find_local(name);
      if (prior && *prior >= scope.first) return failure(duplicate_local_name, pos);
      ++pos;
      const bool array = kind(pos) == l_square;
      if (array ? !admitted_array_element(in, type) : !pointer && !local_integer(type))
        return failure(unsupported_local_declarator, array ? pos : at);
      // Scope starts after the declarator (N3096 §6.2.1/7). Until the
      // initializer completes, the new slot cannot be read or addressed.
      const u32 index = u32(locals.size());
      ++active_locals;
      if (scope.nested) scope.previous.emplace_back(name, prior);
      slots.insert_or_assign(name, index);
      locals.push_back({name, type, ast::EntityId::none, ast::NodeId::none, 0});
      const auto init = array ? array_initializer(name, type, pos) : scalar_initializer(name, type, pos);
      if (!init) return std::unexpected(init.error());
      if (kind(pos) != semi && kind(pos) != comma) return failure(expected_semicolon, pos);
      locals[index].type = init->type;
      const auto var = builder.add(ast::LocalVar{index, {init->node, init->at - first}, ast::EntityId::none},
                                   pos + 1 - first);
      locals[index].decl = var;
      vars.push_back({var, first - at});
      if (kind(pos++) == semi) break;
    }
    return success(std::pair{builder.add(ast::DeclStmt{builder.list(vars)}, pos - at), pos});
  };

  const auto expression_end = [&](u32 semicolon_at) {
    while (kind(semicolon_at) != semi && kind(semicolon_at) != r_brace && kind(semicolon_at) != eof) ++semicolon_at;
    return semicolon_at;
  };
  const auto return_end = [&](u32 at) -> std::expected<u32, IntReturnBodyError> {
    // A void return cannot carry even a void expression (N3096 §6.8.6.4/1).
    if (returns_void && kind(at + 1) != semi) return failure(value_in_void_return, at + 1);
    if (!returns_void && kind(at + 1) == semi) return failure(missing_return_value, at + 1);
    const auto end_at = expression_end(at + 1);
    if (kind(end_at) != semi) return failure(expected_semicolon, end_at);
    return success(end_at);
  };
  // Only the exact *p++ operand of a scalar compound store may
  // advance a pointer here. Ordinary indirection uses the expression parser.
  const auto read_and_advance = [&](u32 expression_at) -> std::expected<IntExpression, IntReturnBodyError> {
    const u32 operand_at = expression_at + 1;
    const u32 suffix = operand_at + 1;
    const auto name = name_at(operand_at);
    const auto index = find_local(name);
    if (!index) {
      if (lookup(name)) return failure(unsupported_indirection, operand_at);
      return std::unexpected(IntReturnBodyError{begin + operand_at, IntExpressionProblem::unresolved_identifier});
    }
    const auto pointer_type = locals[*index].type;
    if (!ast::is_pointer(in, pointer_type)) return failure(indirection_requires_pointer, expression_at);
    const auto pointee = ast::pointee_of(in, pointer_type);
    if (ast::is_void(in, pointee)) return failure(unsupported_indirection, operand_at);

    if (ast::cv_of(pointer_type) != ast::Cv::none)
      return failure(unmodifiable_pointer_increment, suffix);

    // Postfix ++ yields the old pointer and advances the slot once (N3096
    // §6.5.2.4/2). Keep the pointee qualifiers until the final read
    // (§§6.5.3.2/4, 6.3.2.1/2, N3220 §§6.5.4.2/4, 6.3.2.1/2).
    using enum ast::ValueCategory;
    const auto object = builder.add(ast::LocalRef{{pointer_type, lvalue, 0}, *index}, 1);
    const auto address = builder.add(ast::Unary{{pointer_type, prvalue, 0}, ast::UnaryOp::post_inc, {object, 0}}, 2);
    const auto referent = builder.add(ast::Unary{{pointee, lvalue, 0}, ast::UnaryOp::deref, {address, 1}}, 3);
    return IntExpression{referent, pointee, lvalue};
  };
  const auto build_return = [&](u32 at, u32 semicolon_at) -> std::expected<ast::NodeId, IntReturnBodyError> {
    if (returns_void) return success(builder.add(ast::Return{}, 2));
    const u32 expression_at = at + 1;
    if (kind(expression_at) == star) {
      if (expression_at + 1 == semicolon_at) return failure(missing_indirection_operand, semicolon_at);
      if (kind(expression_at + 1) == identifier && kind(expression_at + 2) == plusplus)
        return failure(unsupported_indirection, expression_at + 2);
    }
    const auto calls = call_context();
    const auto value = analyze_int_expression(in, builder, target, region, begin + expression_at, begin + semicolon_at,
                                              ResolveIntLocal{resolve}, &calls);
    if (!value) {
      // Preserve the specific diagnostics for a single named operand.
      if (kind(expression_at) == star && kind(expression_at + 1) == identifier && expression_at + 2 == semicolon_at &&
          value.error().problem == IntExpressionProblem::unsupported_identifier_operand) {
        const auto slot = find_local(name_at(expression_at + 1));
        if (slot && !ast::is_pointer(in, locals[*slot].type)) return failure(indirection_requires_pointer, expression_at);
        return failure(unsupported_indirection, expression_at + 1);
      }
      return std::unexpected(expression_error(value.error()));
    }
    // Return applies assignment conversion (N3096 §6.8.6.4/3, N3220 §6.8.7.5/3).
    // For an unrepresentable conversion to a signed type, current x86-64 Linux,
    // AArch64 Linux and AArch64 Darwin use the low bits at the destination
    // width interpreted as two's complement (both drafts §6.3.1.3/3).
    const auto expression = convert_int_expression(builder, *value, ast::without_cv(function.ret));
    return success(builder.add(ast::Return{{expression, 1}}, semicolon_at + 1 - at));
  };

  using ParsedNode = std::expected<std::pair<ast::NodeId, u32>, IntReturnBodyError>;
  const auto step_token = [](lex::Tk token) { return token == plusplus || token == minusminus; };
  // These stores are always discarded. The shared prefix and compound
  // lvalue categories never escape the void conversion as C expression results.
  const auto discard = [&](ast::NodeId value, u32 width) {
    const auto void_type = ast::builtin(in, ast::Builtin::void_);
    return builder.add(ast::builtin_conversion(value, ast::ConversionKind::to_void, void_type), width);
  };
  const auto operation_operand = [&](u32 at, u32 rhs_end, bool first) -> ParsedNode {
    if (kind(at) == identifier && kind(at + 1) == l_paren) {
      const auto calls = call_context();
      const auto call = analyze_comma_operand(in, builder, target, region, begin + at, begin + rhs_end,
                                              ResolveIntLocal{resolve}, calls, ExpressionUse::discarded_call);
      if (!call) return std::unexpected(expression_error(call.error()));
      const auto next = call->next - begin;
      auto node = call->expression.node;
      // Preserve the true call type for ABI lowering. Only a nonvoid
      // operand in a chain needs an explicit discarded-value conversion.
      if ((!first || next != rhs_end) && !ast::is_void(in, call->expression.type))
        node = discard(node, next - at);
      return std::pair{node, next};
    }
    const bool prefix = step_token(kind(at));
    const u32 target_at = at + prefix;
    u32 after = target_at + 1;
    const bool indexed = after < rhs_end && kind(after) == l_square;
    if (kind(target_at) != identifier && !(indexed && kind(target_at) == int_lit))
      return failure(expected_for_step_target, target_at);
    IntExpression object;
    if (indexed) {
      // N3096 §§6.5.2.1, 6.5.16. Keep the subscript lvalue intact. The
      // address calculation must be inert on this shared assignment path.
      do {
        u32 depth = 1;
        while (++after < rhs_end) {
          if (kind(after) == l_square) ++depth;
          if (kind(after) == r_square && --depth == 0) break;
        }
        if (after == rhs_end) return failure(unmodifiable_indexed_target, after);
        ++after;
      } while (after < rhs_end && kind(after) == l_square);
      auto calls = call_context();
      calls.allow_evaluated_effects = false;
      const auto lhs = analyze_int_expression(in, builder, target, region, begin + target_at, begin + after,
                                              ResolveIntLocal{resolve}, &calls);
      if (!lhs) return std::unexpected(expression_error(lhs.error()));
      const bool char_store = !prefix && kind(after) == equal && lhs->type == ast::builtin(in, ast::Builtin::char_);
      if (lhs->category != ast::ValueCategory::lvalue || (!char_store && !admitted_call_integer(in, lhs->type)))
        return failure(unmodifiable_indexed_target, target_at + 1);
      object = *lhs;
    } else {
      const auto slot = find_local(name_at(target_at));
      const bool step = prefix || step_token(kind(after));
      const auto problem = step ? unsupported_for_step_target : unsupported_while_assignment_target;
      if (!slot) return failure(problem, target_at);
      const auto type = locals[*slot].type;
      // A discarded pointer step uses the shared scaled update. The
      // pointer object must be modifiable, its element need not be
      // (N3096 §§6.5.2.4, 6.5.3.1, 6.5.6).
      const bool offset = kind(after) == plusequal || kind(after) == minusequal;
      const bool pointer_step = (step || offset) && admitted_call_pointer(in, type) &&
                                ast::cv_of(type) == ast::Cv::none && !ast::is_void(in, ast::pointee_of(in, type));
      const bool simple = !step && kind(after) == equal;
      if (!pointer_step && !(simple ? modifiable_local_integer(in, type) : admitted_call_integer(in, type)))
        return failure(problem, target_at);
      object = int_local_designator(builder, type, *slot);
    }
    const auto slot_type = object.type;
    if (prefix || step_token(kind(after))) {
      const u32 end_at = after + !prefix;
      if (end_at != rhs_end && kind(end_at) != comma) return failure(unexpected_for_step_tail, end_at);
      // N3096 §§6.5.2.4, 6.5.3.1 (N3220 §§6.5.3.5, 6.5.4.1).
      using U = ast::UnaryOp;
      const auto op = prefix ? (kind(at) == plusplus ? U::pre_inc : U::pre_dec)
                             : (kind(after) == plusplus ? U::post_inc : U::post_dec);
      const auto category = prefix ? ast::ValueCategory::lvalue : ast::ValueCategory::prvalue;
      const auto update = builder.add(ast::Unary{{slot_type, category, 0}, op, {object.node, target_at - at}}, end_at - at);
      return std::pair{discard(update, end_at - at), end_at};
    }
    using A = sema::Sema::AsgOp;
    const auto op = sema::assignment_operator(kind(after));
    if (!op) return failure(expected_while_assignment, after);
    // Shift assignments need independent promotions and C shift preconditions.
    if (*op == A::shl || *op == A::shr) return failure(unsupported_loop_shift_assignment, after);
    const bool compound = *op != A::assign;
    const u32 rhs_at = after + 1;
    if (rhs_at == rhs_end || kind(rhs_at) == comma) return failure(missing_assignment_value, rhs_at);
    IntExpression value;
    if (compound && rhs_end >= rhs_at + 3 && (rhs_at + 3 == rhs_end || kind(rhs_at + 3) == comma) &&
        kind(rhs_at) == star &&
        kind(rhs_at + 1) == identifier && kind(rhs_at + 2) == plusplus) {
      if (indexed || ast::is_pointer(in, slot_type)) return failure(unsupported_indirection, rhs_at + 2);
      const auto read = read_and_advance(rhs_at);
      if (!read) return std::unexpected(read.error());
      value = *read;
      rhs_end = rhs_at + 3;
    } else {
      // A call could observe or modify the destination before its implicit
      // read. Let the parser distinguish calls in unevaluated sizeof operands.
      auto calls = call_context();
      calls.allow_evaluated_effects = !compound && !indexed;
      const auto rhs = analyze_comma_operand(in, builder, target, region, begin + rhs_at, begin + rhs_end,
                                             ResolveIntLocal{resolve}, calls, ExpressionUse::integer_value);
      if (!rhs) {
        if (compound && rhs.error().problem == IntExpressionProblem::unsupported_literal_type)
          return failure(unsupported_compound_assignment_operand, rhs.error().token - begin);
        return std::unexpected(expression_error(rhs.error()));
      }
      value = rhs->expression;
      rhs_end = rhs->next - begin;
    }
    const u32 assignment_width = rhs_end - at;
    if (!compound) {
      const auto store = assign_integer(in, builder, object, value, rhs_at - at, assignment_width);
      return std::pair{discard(store.node, assignment_width), rhs_end};
    }
    // Non-shift integer compounds compute in the common type and convert
    // back once at the store (N3096 §§6.3.1.8, 6.5.16.2/3). Only a distinct
    // pointer slot can advance during evaluation of the right operand.
    auto computation = slot_type;
    if (!ast::is_pointer(in, slot_type)) {
      const auto common = ast::usual_arithmetic(in, target, slot_type, value.type);
      if (!common) return failure(unsupported_compound_assignment_operand, rhs_at);
      computation = *common;
    }
    // N3096 §§6.5.6 and 6.5.16.2. Keep the pointer computation type,
    // promoting only the offset for the shared scaled addition or subtraction.
    const auto operand = ast::is_pointer(in, slot_type) ? ast::promoted(in, target, value.type) : computation;
    const auto converted = convert_int_expression(builder, value, operand);
    // In C the assignment result is a non-lvalue and this grammar discards it.
    // Normalize the storage operation under a void conversion. The shared RHS-first
    // lowering is valid because designating the nonvolatile object has no observable
    // effect (N3096 §§6.5.16/3, 6.5.16.1/2; N3220 §§6.5.17.1/3, 6.5.17.2/2).
    const auto store = builder.add(ast::Assign{{slot_type, ast::ValueCategory::lvalue, 0},
        sema::Sema::assignment_node_operator(*op), {object.node, 0}, {converted, rhs_at - at}, computation}, assignment_width);
    return std::pair{discard(store, assignment_width), rhs_end};
  };
  // N3096 §6.5.17, N3220 §6.5.18. Each comma sequences two discarded
  // operations within one full expression. Parse once, so commas nested
  // inside calls cannot split the chain or duplicate dependency recording.
  const auto operation = [&](u32 at, u32 end_at) -> std::expected<ast::NodeId, IntReturnBodyError> {
    const auto first = operation_operand(at, end_at, true);
    if (!first) return std::unexpected(first.error());
    auto [chain, pos] = *first;
    const ast::ExprInfo info{ast::builtin(in, ast::Builtin::void_), ast::ValueCategory::prvalue, 0};
    for (u32 count = 1; pos < end_at; ++count) {
      // Bound the left spine for recursive consumers of the shared AST.
      if (count == 128) return failure(too_many_comma_operands, pos);
      const auto right = pos + 1;
      if (right == end_at || kind(right) == comma) return failure(missing_comma_operand, right);
      const auto next = operation_operand(right, end_at, false);
      if (!next) return std::unexpected(next.error());
      pos = next->second;
      chain = builder.add(ast::OrderedBinary{info, ast::OrderedOp::comma, {chain, 0}, {next->first, right - at}},
                          pos - at);
    }
    return chain;
  };
  const auto operation_statement = [&](u32 at, u32 semicolon) -> ParsedNode {
    const auto value = operation(at, semicolon);
    if (!value) return std::unexpected(value.error());
    const auto statement = builder.add(ast::ExprStmt{{*value, 0}}, semicolon + 1 - at);
    return success(std::pair{statement, semicolon + 1});
  };

  // An unmatched ')' closes the header; parentheses within a clause
  // belong to its expression, including calls with multiple arguments.
  const auto clause_end = [&](u32 pos) {
    u32 depth = 0;
    for (;; ++pos) {
      const auto token = kind(pos);
      if (token == r_paren && depth == 0) return pos;
      if (token == eof || token == r_brace || token == semi || token == kw_return || token == kw_else ||
          token == l_brace) return pos;
      if (token == l_paren) ++depth;
      if (token == r_paren) --depth;
    }
  };
  const auto condition = [&](u32 condition_at, u32 close_paren) -> std::expected<ast::NodeId, IntReturnBodyError> {
    const auto calls = call_context();
    const auto test = analyze_int_expression(in, builder, target, region, begin + condition_at, begin + close_paren,
                                             ResolveIntLocal{resolve}, &calls);
    if (!test) return std::unexpected(expression_error(test.error()));
    // Convert the controlling full expression by comparing its value with zero in its
    // own type (N3096 §§6.8, 6.8.4.1, 6.8.5; N3220 §§6.8.1, 6.8.5.2, 6.8.6.1).
    const auto bool_type = ast::builtin(in, ast::Builtin::bool_);
    return success(int_truth_value(builder, *test, bool_type));
  };

  // Bound recursive statement consumers as well as descent. The outer
  // function body is level zero and siblings do not consume depth.
  constexpr u32 max_nesting = 128;
  struct Selection {
    ast::QualType type;
    u32 entry_locals;
    std::unordered_set<ast::ConstId> values;
    bool has_default = false;
  };
  struct Control {
    Selection* selection;
    bool in_loop;
    bool has_break = false;
  };
  std::optional<u32> terminal_for;
  const auto statement = [&](this auto&& parse, u32 at, u32 nesting, Control* enclosing, Scope* block = nullptr) -> ParsedNode {
    const auto token = kind(at);
    if (token == semi) return std::pair{builder.add(ast::ExprStmt{}, 1), at + 1};
    if (token == kw_break || token == kw_continue) {
      // N3096 §§6.8.6.2–3. A switch intercepts break but inherits the nearest
      // loop for continue. Shared lowering supplies its exit and continuation targets.
      const bool exits = token == kw_break;
      if (!enclosing || (!exits && !enclosing->in_loop)) return failure(exits ? misplaced_break : misplaced_continue, at);
      if (kind(at + 1) != semi) return failure(expected_semicolon, at + 1);
      if (exits) enclosing->has_break = true;
      const auto jump = exits ? builder.add(ast::Break{}, 2) : builder.add(ast::Continue{}, 2);
      return std::pair{jump, at + 2};
    }
    if (token == identifier || step_token(token) || (token == int_lit && kind(at + 1) == l_square)) {
      const auto semicolon = expression_end(at + 1);
      if (kind(semicolon) != semi) return failure(expected_semicolon, semicolon);
      return operation_statement(at, semicolon);
    }
    if (token == kw_return) {
      const auto semicolon = return_end(at);
      if (!semicolon) return std::unexpected(semicolon.error());
      const auto result = build_return(at, *semicolon);
      if (!result) return std::unexpected(result.error());
      return success(std::pair{*result, *semicolon + 1});
    }
    if (token != l_brace && token != kw_if && token != kw_while && token != kw_for && token != kw_do &&
        token != kw_switch && token != kw_case && token != kw_default)
      return failure(unsupported_statement, at);
    if (nesting > max_nesting || stack::deep()) return failure(statement_nesting_too_deep, at);

    // N3096 §§6.8.1, 6.8.4.2. A label belongs to the closest switch,
    // even within a loop. In a compound it can precede a declaration or }.
    if (token == kw_case || token == kw_default) {
      auto* selection = enclosing ? enclosing->selection : nullptr;
      const bool is_case = token == kw_case;
      if (!selection) return failure(is_case ? misplaced_case : misplaced_default, at);
      // Shared switch lowering only begins bypassed vacuous lifetimes.
      // Count active declarations including shadowed names, excluding closed scopes.
      if (active_locals != selection->entry_locals) return failure(unsupported_case_entry, at);
      u32 pos = at + 1;
      ast::ConstId value = ast::ConstId::none;
      if (is_case) {
        const bool negative = kind(pos) == minus;
        if (negative || kind(pos) == plus) ++pos;
        if (kind(pos) != int_lit && kind(pos) != char_lit) return failure(unsupported_case_value, at + 1);
        const auto literal = analyze_int_expression(in, builder, target, region, begin + pos, begin + pos + 1);
        if (!literal) return std::unexpected(expression_error(literal.error()));
        value = builder.get<ast::Literal>(literal->node).value;
        // Apply unary minus at the literal width before converting to the
        // promoted control type. In particular, -1u widens as UINT_MAX.
        if (negative) value = ast::int_value(in, target, literal->type, ast::wide::neg(ast::int_bits(in, value)));
        value = ast::convert_integral(in, target, value, selection->type);
        if (!selection->values.insert(value).second) return failure(duplicate_case, at);
        ++pos;
      } else if (std::exchange(selection->has_default, true)) {
        return failure(duplicate_default, at);
      }
      if (kind(pos) != colon) return failure(expected_case_colon, pos);
      ++pos;
      ast::Child child;
      if (!block || kind(pos) != r_brace) {
        const auto item = block && starts_declaration(pos) ? declaration(pos, *block)
                                                            : parse(pos, nesting + 1, enclosing, block);
        if (!item) return std::unexpected(item.error());
        child = {item->first, pos - at};
        pos = item->second;
      }
      const auto label = is_case ? builder.add(ast::Case{value, child}, pos - at)
                                 : builder.add(ast::Default{child}, pos - at);
      return std::pair{label, pos};
    }
    if (token == l_brace) {
      const bool outer = nesting == 0;
      Scope scope{outer ? 0u : u32(locals.size()), !outer, {}};
      std::vector<ast::Child> children;
      u32 next = at + 1;
      bool final_return = false;
      bool final_unbounded_for = false;
      while (kind(next) != r_brace) {
        if (kind(next) == eof) return failure(expected_close_brace, next);
        if (final_return) return failure(unsupported_statement, next);
        final_return = outer && !returns_void && kind(next) == kw_return;
        const auto item = starts_declaration(next) ? declaration(next, scope) : parse(next, nesting + 1, enclosing, &scope);
        if (!item) return std::unexpected(item.error());
        final_unbounded_for = outer && terminal_for == next;
        children.push_back({item->first, next - at});
        next = item->second;
      }
      // Shared function lowering terminates a live void fallthrough.
      if (outer && !returns_void && !final_return && !final_unbounded_for) return failure(unsupported_statement, next);
      // Bindings end at the closing brace. The shared Compound ends each
      // local's lifetime on exit (N3096 §§6.2.1, 6.2.4/6, 6.8.2).
      leave_scope(scope);
      ++next;
      return success(std::pair{builder.add(ast::Compound{builder.list(children)}, next - at), next});
    }

    if (token == kw_switch) {
      if (kind(at + 1) != l_paren) return failure(expected_switch_open_paren, at + 1);
      const auto close = clause_end(at + 2);
      if (kind(close) != r_paren) return failure(expected_switch_close_paren, close);
      const auto calls = call_context();
      const auto test = analyze_int_expression(in, builder, target, region, begin + at + 2, begin + close,
                                               ResolveIntLocal{resolve}, &calls);
      if (!test) return std::unexpected(expression_error(test.error()));
      Selection selection{ast::promoted(in, target, test->type), active_locals, {}};
      const auto promoted = convert_int_expression(builder, *test, selection.type);
      Control context{&selection, enclosing && enclosing->in_loop};
      const auto body = parse(close + 1, nesting + 1, &context);
      if (!body) return std::unexpected(body.error());
      const ast::Switch dispatch{{}, {promoted, 2}, {body->first, close + 1 - at}};
      return std::pair{builder.add(dispatch, body->second - at), body->second};
    }

    Control loop_context{enclosing ? enclosing->selection : nullptr, true};
    if (token == kw_for) {
      // Clause 1 runs once and introduces a scope containing both later
      // clauses and the body (N3096 §6.8.5.3, N3220 §6.8.6.4). The shared
      // For ends that scope on loop exit and treats an absent test as true.
      if (kind(at + 1) != l_paren) return failure(expected_for_open_paren, at + 1);
      Scope scope{u32(locals.size()), true, {}};
      const u32 init_at = at + 2;
      const auto initializer = [&]() -> ParsedNode {
        if (starts_declaration(init_at)) return declaration(init_at, scope);
        const auto end_at = clause_end(init_at);
        if (kind(end_at) != semi) return failure(expected_for_header_semicolon, end_at);
        if (init_at == end_at) return success(std::pair{builder.add(ast::ExprStmt{}, 1), end_at + 1});
        return operation_statement(init_at, end_at);
      }();
      if (!initializer) return std::unexpected(initializer.error());
      const u32 test_at = initializer->second;
      const u32 test_end = clause_end(test_at);
      if (kind(test_end) != semi) return failure(expected_for_header_semicolon, test_end);
      ast::Child truth, increment;
      if (test_at != test_end) {
        const auto test = condition(test_at, test_end);
        if (!test) return std::unexpected(test.error());
        truth = {*test, test_at - at};
      }
      const u32 step_at = test_end + 1;
      const u32 close = clause_end(step_at);
      if (kind(close) != r_paren) return failure(expected_for_close_paren, close);
      if (step_at != close) {
        const auto value = operation(step_at, close);
        if (!value) return std::unexpected(value.error());
        increment = {*value, step_at - at};
      }
      const auto body = parse(close + 1, nesting + 1, &loop_context);
      if (!body) return std::unexpected(body.error());
      leave_scope(scope);
      // N3096 §6.8.5.3/2. An omitted control is a nonzero constant.
      // A break in a nested loop cannot make this loop fall through.
      if (nesting == 1 && truth.id == ast::NodeId::none && !loop_context.has_break)
        terminal_for = at;
      const ast::For loop{{initializer->first, init_at - at}, truth, increment, {body->first, close + 1 - at}};
      return success(std::pair{builder.add(loop, body->second - at), body->second});
    }

    // N3096 §6.8.5.2. Parse the do body before its test so block
    // bindings have left scope. The shared Do node retests on continue.
    const bool post_test = token == kw_do;
    const bool looping = token == kw_while || post_test;
    ast::Child do_body;
    u32 control = at;
    if (post_test) {
      const auto body = parse(at + 1, nesting + 1, &loop_context);
      if (!body) return std::unexpected(body.error());
      do_body = {body->first, 1};
      control = body->second;
      if (kind(control) != kw_while) return failure(expected_do_while, control);
    }
    if (kind(control + 1) != l_paren)
      return failure(looping ? expected_while_open_paren : expected_if_open_paren, control + 1);
    const u32 close = clause_end(control + 2);
    if (kind(close) == l_brace)
      return std::unexpected(IntReturnBodyError{begin + close, IntExpressionProblem::unsupported_token});
    if (kind(close) != r_paren) return failure(looping ? expected_while_close_paren : expected_if_close_paren, close);
    const auto test = condition(control + 2, close);
    if (!test) return std::unexpected(test.error());
    const ast::Child truth{*test, control + 2 - at};
    if (post_test) {
      if (kind(close + 1) != semi) return failure(expected_semicolon, close + 1);
      return std::pair{builder.add(ast::Do{do_body, truth}, close + 2 - at), close + 2};
    }
    const auto body = parse(close + 1, nesting + 1, looping ? &loop_context : enclosing);
    if (!body) return std::unexpected(body.error());
    const ast::Child controlled{body->first, close + 1 - at};
    u32 next = body->second;
    if (looping) {
      // The shared loop retests before every execution (N3096 §6.8.5.1).
      return success(std::pair{builder.add(ast::While{truth, controlled}, next - at), next});
    }
    // The recursive call has consumed any else belonging to a nearer if
    // (N3096 §6.8.4.1/3, N3220 §6.8.5.2/3).
    ast::Child alternative;
    if (kind(next) == kw_else) {
      const u32 start = next + 1;
      const auto other = parse(start, nesting + 1, enclosing);
      if (!other) return std::unexpected(other.error());
      alternative = {other->first, start - at};
      next = other->second;
    }
    return success(std::pair{builder.add(ast::If{{}, truth, controlled, alternative}, next - at), next});
  };

  const auto body = statement(0, 0, nullptr);
  if (!body) return std::unexpected(body.error());
  if (tokens.size() != body->second) return failure(unexpected_token_after_body, body->second);
  return builder.commit(ast::BodySema{.tree = body->first,
                                      .locals = builder.seq(std::span<const ast::LocalRec>(locals)),
                                      .expansions = builder.seq(std::span<const ast::ExpansionRec>{}),
                                      .dependent_calls = builder.seq(std::span<const u32>{}),
                                      .closures = builder.seq(std::span<const ast::ClosureDef>{})});
}

}  // namespace ycxx::c23
