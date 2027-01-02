module ycxx.c23.translation_unit;

import std;
import ycxx.ast;
import ycxx.c23.builtin_specifiers;
import ycxx.c23.direct_int_call;
import ycxx.c23.direct_prototype;
import ycxx.c23.function_declarations;
import ycxx.c23.int_expression;
import ycxx.c23.int_return_body;
import ycxx.diagnostics;
import ycxx.lex;
import ycxx.pp;
import ycxx.sema;
import ycxx.sema.closed_predicate;
import ycxx.sema.integer_literal;

namespace ycxx::c23 {
namespace {

struct PendingEnumerator {
  ast::NameId name;
  ast::u32 token;
  ast::Bits128 value;
};

struct TypedefBinding {
  ast::QualType type;
  ast::Loc at;
  bool va_list_alias = false;
};

// Find an item boundary without parsing statements. The body analyzer owns the grammar.
ast::u32 body_end(std::span<const lex::Tok> tokens, ast::u32 open) {
  ast::u32 braces = 1;
  ast::u32 pos = open + 1;
  for (; pos < tokens.size() && tokens[pos].kind != lex::Tk::eof; ++pos) {
    if (tokens[pos].kind == lex::Tk::l_brace) ++braces;
    if (tokens[pos].kind == lex::Tk::r_brace && --braces == 0) return pos + 1;
  }
  return pos;
}

constexpr std::string_view invalid_bit_field_message = "a C bit-field cannot be the operand of unary & or sizeof";

std::string_view generic_diagnostic(IntExpressionProblem problem) {
  using enum IntExpressionProblem;
  switch (problem) {
    case expected_generic_open_paren: return "expected '(' after C _Generic";
    case expected_generic_comma: return "expected ',' after C _Generic controlling expression";
    case unsupported_generic_controller: return "unsupported C _Generic controlling type";
    case invalid_generic_type: return "invalid C _Generic association type";
    case unsupported_generic_type: return "unsupported C _Generic association type";
    case expected_generic_colon: return "expected ':' after C _Generic association type or default";
    case duplicate_generic_type: return "duplicate compatible association type in C _Generic";
    case duplicate_generic_default: return "duplicate default association in C _Generic";
    case unmatched_generic_type: return "C _Generic controlling type matches no association and has no default";
    case expected_generic_close_paren: return "expected ')' after C _Generic associations";
    default: return {};
  }
}

// N3096 §§6.3.2.1, 6.5.3.2, 6.5.6, 6.6, 6.7.10. Keep the symbolic
// object or literal for relocation. Do not fetch even a const pointer
// object or manufacture interpreter storage for an external definition.
std::expected<ast::ConstId, IntReturnBodyError> static_pointer_value(
    ast::Interners& in, const ast::Target& target, ast::Compatibility mode,
    ast::Builder& builder, IntExpression expression, ast::Loc begin) {
  using enum ast::ConversionKind;
  const auto unsupported = std::unexpected(IntReturnBodyError{
      begin.offset, IntExpressionProblem::unsupported_pointer_assignment});
  const auto error = [](ast::u32 token, std::string detail) {
    return std::unexpected(IntReturnBodyError{token, IntReturnBodyProblem::nonconstant_address_initializer,
                                              std::move(detail)});
  };
  const auto type_of = [&](ast::NodeId id) {
    return ast::dispatch<ast::Nodes>(ast::kind_of(id), [&]<class T>(std::type_identity<T>) -> ast::QualType {
      if constexpr (requires(T node) { node.info.type; }) return builder.get<T>(id).info.type;
      else return {};
    });
  };
  struct Step {
    IntExpression amount;
    ast::u32 at;
    ast::QualType element;
    bool subtract;
  };
  std::vector<Step> steps;
  bool decayed = false;
  ast::Child cursor{expression.node, begin.offset};
  const auto descend = [&](ast::Child child) { cursor = {child.id, cursor.at + child.at}; };
  const auto ungroup = [&] {
    while (ast::kind_of(cursor.id) == ast::Nodes::index_of<ast::Paren>())
      descend(builder.get<ast::Paren>(cursor.id).operand);
  };
  for (;;) {
    ungroup();
    const auto id = cursor.id;
    if (ast::kind_of(id) == ast::Nodes::index_of<ast::ImplicitConversion>()) {
      const auto conversion = builder.get<ast::ImplicitConversion>(id);
      if (conversion.conversion == null_pointer) {
        if (!steps.empty()) return error(steps.back().at, "arithmetic on a null pointer");
        return static_scalar_zero(in, target, expression.type);
      }
      descend(conversion.operand);
      // N3096 §§6.3.2.1/4, 6.6. A function address has the same
      // symbolic base as an object address, but never an element offset.
      if (conversion.conversion == function_to_pointer) {
        if (!steps.empty()) return unsupported;
        break;
      }
      if (conversion.conversion == array_to_pointer) {
        decayed = true;
        break;
      }
      if (conversion.conversion != qualification && conversion.conversion != pointer) return unsupported;
    } else if (ast::kind_of(id) == ast::Nodes::index_of<ast::Unary>()) {
      const auto unary = builder.get<ast::Unary>(id);
      if (unary.op != ast::UnaryOp::address_of) return unsupported;
      descend(unary.operand);
      ungroup();
      // &*p cancels. In &a[i] the underlying addition still takes place.
      if (ast::kind_of(cursor.id) != ast::Nodes::index_of<ast::Unary>()) break;
      const auto operand = builder.get<ast::Unary>(cursor.id);
      if (operand.op != ast::UnaryOp::deref) return unsupported;
      descend(operand.operand);
    } else if (ast::kind_of(id) == ast::Nodes::index_of<ast::Binary>()) {
      const auto binary = builder.get<ast::Binary>(id);
      const bool subtract = binary.op == ast::BinaryOp::sub;
      if ((!subtract && binary.op != ast::BinaryOp::add) || !ast::is_pointer(in, binary.info.type))
        return unsupported;
      const bool left = ast::is_pointer(in, type_of(binary.lhs.id));
      const auto amount = left ? binary.rhs : binary.lhs;
      steps.push_back({{amount.id, type_of(amount.id)}, cursor.at + amount.at,
                       ast::pointee_of(in, binary.info.type), subtract});
      descend(left ? binary.lhs : binary.rhs);
    } else {
      return unsupported;
    }
  }
  ungroup();
  sema::Types types(in, target);
  sema::Values values(in, types);
  ast::ConstId base;
  if (ast::kind_of(cursor.id) == ast::Nodes::index_of<ast::DeclRef>()) {
    base = values.entity(builder.get<ast::DeclRef>(cursor.id).entity);
  } else if (ast::kind_of(cursor.id) == ast::Nodes::index_of<ast::Literal>()) {
    base = builder.get<ast::Literal>(cursor.id).value;
    if (!in.values.is<ast::VString>(base)) return unsupported;
  } else {
    return unsupported;
  }
  if (steps.empty()) return values.address(expression.type, base, 0);

  // Check each move, including intermediate one-past positions. Ordinary
  // promoted offsets fit the shared wide arithmetic without narrowing or
  // negating the signed minimum. Scalars act as arrays of one (§6.5.6/8).
  const auto type = type_of(cursor.id);
  const auto object = types.rec(type);
  // N3096 §§6.3.2.1, 6.5.6. Only decay selects an element. &a
  // steps over the entire array, without appending a subobject path.
  const auto element = decayed ? object.inner : type;
  const auto layout = types.fixed_scalar_placement(element);
  if (!layout) return unsupported;
  ast::u64 index = 0;
  for (const auto& step : std::views::reverse(steps)) {
    if (types.object_unqualified(element) != types.object_unqualified(step.element)) return unsupported;
    auto value = checked_integer_operand(in, target, mode, builder, step.amount, {begin.item, step.at});
    if (!value) return error(value.error().where.offset, std::move(value.error().message));
    const auto by = ast::int_bits(in, *value);
    if (decayed && object.bound_value == ast::ConstId::none && !ast::wide::is_zero(by))
      return error(step.at, "unsupported nonzero offset with unknown array bound");
    const auto next = step.subtract ? ast::wide::sub(ast::bits_of(index), by)
                                    : ast::wide::add(ast::bits_of(index), by);
    if (next.hi || next.lo > (decayed ? object.bound : 1))
      return error(step.at, "pointer moves outside the object and its one-past position");
    index = next.lo;
  }
  if (!std::in_range<ast::u32>(index)) return error(steps.front().at, "unsupported array path index");
  const auto placement = ast::array_placed(*layout, index, ast::ptrdiff_max_bytes(target));
  if (placement.overflow) return error(steps.front().at, "address offset exceeds target limit");
  const ast::u32 path = static_cast<ast::u32>(index);
  return values.address(expression.type, base, static_cast<std::int64_t>(placement.size),
                        std::span<const ast::u32>(&path, decayed ? 1 : 0));
}

bool invalid_constant_operand(IntExpressionProblem problem) {
  using enum IntExpressionProblem;
  switch (problem) {
    case invalid_offset_type:
    case invalid_offset_member:
    case unsupported_offset_index:
    case expected_generic_open_paren:
    case expected_generic_comma:
    case invalid_generic_type:
    case expected_generic_colon:
    case duplicate_generic_type:
    case duplicate_generic_default:
    case unmatched_generic_type:
    case expected_generic_close_paren:
    case unresolved_identifier:
    case invalid_integer_constant:
    case invalid_character_constant:
    case expected_expression:
    case expected_close_paren:
    case expected_conditional_colon:
    case invalid_assignment_target:
    case invalid_pointer_compound:
    case invalid_pointer_order:
    case invalid_boolean_pointer_compound:
    case invalid_void_conditional:
    case invalid_pointer_conditional:
    case invalid_update_target:
    case expected_alignof_open_paren:
    case expected_alignof_close_paren:
    case invalid_alignof_type:
    case incomplete_alignof_type:
    case incomplete_sizeof_type: return true;
    default: return false;
  }
}

std::expected<std::pair<ast::NodeId, ast::u32>, TranslationUnitError> analyze_static_assertion(
    ast::Interners& in, const ast::Target& target, ast::Compatibility compatibility, ast::ItemId item,
    const pp::Region& region, ast::u32 begin, std::pmr::memory_resource* arena, const IntCallContext& scope) {
  using ast::u32;
  using enum lex::Tk;
  using enum TranslationUnitProblem;
  const auto kind = [&](u32 token) { return token < region.tokens.size() ? region.tokens[token].kind : eof; };
  const auto fail = [&](u32 token, TranslationUnitFailure problem) {
    return std::unexpected(TranslationUnitError{{item, token}, {}, std::move(problem)});
  };
  if (kind(begin + 1) != l_paren) return fail(begin + 1, expected_assertion_open_paren);

  const u32 condition_begin = begin + 2;
  u32 pos = initializer_end(region.tokens, condition_begin, r_paren);
  const u32 condition_end = pos;
  const lex::Literal* message = nullptr;
  if (kind(pos) == comma) {
    ++pos;
    const auto end = ordinary_string_end(region, pos);
    if (!end) return fail(pos, unsupported_assertion_message);
    message = &region.literal(region.tokens[pos]);
    pos = *end;
  }
  if (kind(pos) != r_paren) return fail(pos, expected_assertion_close_paren);
  if (kind(++pos) != semi) return fail(pos, expected_assertion_end);
  ++pos;

  // N3096 §6.6/3,4,8 and §6.7.11: check the operand subset before evaluation.
  // sizeof checks types at this declaration. No evaluated object read
  // or call reaches the typed predicate, even in a skipped branch.
  using Kind = StaticAssertionError::Kind;
  // Bound draft nodes as in function bodies, including the final predicate.
  if (pos - begin > ast::max_node_index / 8)
    return fail(begin, StaticAssertionError{Kind::unsupported, {}});
  ast::Builder builder(in, arena);
  const auto condition = analyze_int_expression(in, builder, target, region, condition_begin, condition_end,
                                                std::nullopt, &scope, ExpressionUse::integer_constant);
  if (!condition) {
    const auto error = condition.error();
    const auto category = invalid_constant_operand(error.problem) ? Kind::ineligible : Kind::unsupported;
    std::string detail;
    if (const auto reason = generic_diagnostic(error.problem); !reason.empty())
      detail = std::format(": {}", reason);
    else if (error.problem == IntExpressionProblem::unsupported_record_compatibility)
      detail = ": unsupported structure compatibility comparison";
    else if (error.problem == IntExpressionProblem::invalid_bit_field_operand)
      detail = std::format(": {}", invalid_bit_field_message);
    else if (error.problem == IntExpressionProblem::unknown_callback_member)
      detail = ": no such member in C record";
    else if (error.problem == IntExpressionProblem::unsupported_scalar_member_base)
      detail = ": member access requires a complete supported C record";
    const auto previous = error.prior_token.transform([&](u32 token) { return ast::Loc{item, token}; });
    return std::unexpected(TranslationUnitError{{item, error.token}, previous,
                                                StaticAssertionError{category, std::move(detail)}});
  }
  const auto predicate = scalar_truth_value(builder, *condition, ast::builtin(in, ast::Builtin::bool_));

  ast::ConstId text = ast::ConstId::none;
  if (message) {
    sema::Types types(in, target);
    sema::Values values(in, types);
    text = sema::make_string_literal(types, values, ast::builtin(in, ast::Builtin::char_), message->units).value;
  }
  const auto assertion = builder.commit(builder.add(
      ast::StaticAssert{{predicate, condition_begin - begin}, text}, pos - begin));
  const auto checked = in.ast.get<ast::StaticAssert>(assertion);
  auto evaluated = sema::evaluate_closed_predicate(in, target, compatibility, checked.condition.id,
                                                   {item, condition_begin});
  if (!evaluated) {
    auto& failure = evaluated.error();
    return fail(failure.where.offset, StaticAssertionError{Kind::evaluation, std::move(failure.message)});
  }
  if (!*evaluated) {
    std::string detail;
    if (message) {
      detail = ": ";
      for (u32 unit : message->units) detail += static_cast<char>(unit);
    }
    return fail(condition_begin, StaticAssertionError{Kind::failed, std::move(detail)});
  }
  return std::pair{assertion, pos};
}

}  // namespace

// Hosted entry signatures (N3096 §5.1.2.2.1/1, N3220 §5.1.2.3.2/1).
bool supported_main_signature(ast::Interners& in, const ast::TFunction& function, bool hosted) {
  const auto int_type = ast::builtin(in, ast::Builtin::int_);
  if (function.linkage != ast::LangLinkage::c || function.variadic || in.canonical(function.ret) != int_type)
    return false;
  const auto parameters = in.seqs.elements(function.params);
  if (parameters.empty()) return true;
  if (!hosted || parameters.size() != 2 || parameters[0] != int_type) return false;
  // The written array spelling in N3096 §5.1.2.2.1/1 (N3220 §5.1.2.3.2/1)
  // adjusts to the same char ** type.
  const auto char_pointer = ast::pointer_to(in, ast::builtin(in, ast::Builtin::char_));
  return parameters[1] == ast::pointer_to(in, char_pointer);
}

std::expected<FileScopeDeclarations, TranslationUnitError> analyze_translation_unit(
    ast::Interners& in, const ast::Target& target, ast::Compatibility compatibility, ast::Fp128 owner,
    ast::ItemId source_item, const pp::Region& region, std::pmr::memory_resource* arena,
    std::optional<BindFileFunction> bind, bool hosted, std::optional<BindFileIntObject> bind_object,
    std::optional<BindEntity> bind_entity, std::optional<ReportWarning> warn,
    std::optional<ast::QualType> builtin_va_list) {
  using ast::u32;
  using enum lex::Tk;
  using enum TranslationUnitProblem;
  const std::span tokens(region.tokens);
  const auto kind = [&](u32 token) { return token < tokens.size() ? tokens[token].kind : eof; };
  const auto failure = [&](u32 token, TranslationUnitFailure problem, std::optional<ast::Loc> previous = {}) {
    return std::unexpected(TranslationUnitError{ast::Loc{source_item, token}, previous, std::move(problem)});
  };
  // Budget temporary and interned element handles plus native storage
  // across this TU, using the same 256 MiB ceiling as native placement.
  ast::u64 remaining_table_bytes = ast::u64{1} << 28;
  // Both file and block statics require constant initialization. Check
  // the whole closed subset before evaluating only selected operands
  // (§6.6). Convert once as for assignment (§6.7.10/12).
  const auto evaluate_scalar = [&](std::optional<ast::QualType> destination, u32 start, u32 end,
                                    IntCallContext scope, u32* enumerator_end = nullptr)
      -> std::expected<ast::ConstId, IntReturnBodyError> {
    // Reclaim each element's drafts immediately, even for a long table.
    std::pmr::monotonic_buffer_resource scratch;
    ast::Builder builder(in, &scratch);
    const bool pointer = destination && ast::is_pointer(in, *destination);
    if (pointer) scope.destination = destination;
    // An enumerator ends at a top-level comma or closing brace. Let
    // the conditional-expression parser consume nested separators.
    if (enumerator_end) end = start + std::min(end - start, ast::max_node_index / 8);
    const auto use = enumerator_end ? ExpressionUse::constant_prefix
                   : pointer ? ExpressionUse::integer_value : ExpressionUse::integer_constant;
    const auto expression = analyze_int_expression(in, builder, target, region, start, end,
                                                   std::nullopt, &scope, use);
    if (!expression)
      return std::unexpected(IntReturnBodyError{expression.error().token, expression.error().problem});
    if (enumerator_end) {
      const auto next = start + builder.width(expression->node);
      if (next >= end || (kind(next) != comma && kind(next) != r_brace))
        return std::unexpected(IntReturnBodyError{next, IntExpressionProblem::unsupported_token});
      *enumerator_end = next;
    }
    if (pointer) return static_pointer_value(in, target, compatibility, builder, *expression, {source_item, start});
    auto value = integer_constant_value(in, target, compatibility, builder, *expression,
                                        destination.value_or(expression->type), {source_item, start});
    if (!value)
      return std::unexpected(IntReturnBodyError{value.error().where.offset,
          IntReturnBodyProblem::nonconstant_static_initializer, std::move(value.error().message)});
    return *value;
  };
  sema::Types types(in, target);
  // GNU Alternate Keywords. Consume a prefix only at a declaration
  // boundary. The tokens and their expansion sites stay in the region.
  const auto skip_extension_markers = [&](u32& cursor) {
    while (kind(cursor) == kw___extension__) ++cursor;
  };
  const auto declarator_end = [&](u32 token) { return kind(token) == semi || kind(token) == comma; };
  FileScopeFunctions functions(in, owner, compatibility);
  std::unordered_map<ast::NameId, TypedefBinding> typedefs;
  const auto name_at = [&](u32 token) { return in.names.intern(region.name(tokens[token])); };
  const auto declared_typedef = [&](u32 token) -> std::optional<ast::QualType> {
    const auto found = typedefs.find(name_at(token));
    // Only the prototype reader below may adjust a va_list alias.
    // Keep it out of object, member and expression types even on pointer ABIs.
    if (found == typedefs.end() || found->second.va_list_alias) return std::nullopt;
    return found->second.type;
  };
  // Bare function types supply typedef synonyms and member pointees.
  // Other uses need their own declarator adjustment or expression checks.
  const auto lookup_typedef = [&](u32 token) -> std::optional<ast::QualType> {
    const auto type = declared_typedef(token);
    if (type && ast::is_function(in, *type)) return std::nullopt;
    return type;
  };
  FileScopeDeclarations result;
  std::unordered_map<ast::NameId, std::size_t> object_names;
  // N3096 §§6.2.1, 6.2.2/4. An external object can have an identity
  // before any file-scope declaration makes its name visible here.
  std::unordered_set<ast::NameId> block_only;
  std::unordered_map<ast::NameId, u32> first_enum_object;
  const auto linked_object = [&](ast::NameId name) -> const FileScopeIntObject* {
    const auto object = object_names.find(name);
    return object == object_names.end() ? nullptr : &result.objects[object->second];
  };
  const auto find_object = [&](ast::NameId name) {
    return block_only.contains(name) ? nullptr : linked_object(name);
  };
  const auto declare_object = [&](ast::NameId name, ast::QualType object_type, ast::Linkage linkage,
                                  u32 name_token) -> FileScopeIntObject& {
    const auto [object, fresh] = object_names.emplace(name, result.objects.size());
    if (fresh) {
      const auto canonical = in.canonical(object_type);
      const auto scope = linkage == ast::Linkage::internal
          ? ast::mix(ast::seed("ycxx.c23.ordinary.internal_int_object"), owner)
          : ast::seed("ycxx.c23.ordinary.external_int_object");
      const auto entity = bind_object ? (*bind_object)(name, canonical, linkage)
          : in.entities.add<ast::EntityId>(ast::mix(scope, in.names.fp(name)));
      result.objects.push_back({name, entity, linkage, object_type, name_token, std::nullopt, std::nullopt});
    }
    return result.objects[object->second];
  };
  const auto function_entity = [&](ast::NameId name, const FunctionDeclarationGroup& group) {
    // Bind direct enum providers from their first declaration. A later
    // composite type never changes the World key of a scalar-first group.
    const auto first_type = in.types.get<ast::TFunction>(in.canonical(group.first.type));
    return bind && (group.first_enum_component != group.first || types.is_enum(first_type.ret) ||
        std::ranges::any_of(in.seqs.elements(first_type.params), [&](auto p) { return types.is_enum(p); }))
        ? (*bind)(name, group) : in.entities.add<ast::EntityId>(group.identity);
  };
  // N3096 §§6.2.1, 6.2.2, 6.2.7. A first block prototype has
  // external linkage but no file-scope visibility. Use the same entity
  // key without changing the first source site of a later file group.
  FileScopeFunctions block_functions(in, owner, compatibility);
  std::unordered_map<ast::NameId, ast::DeclSema> block_declarations;
  std::unordered_map<ast::NameId, ast::Loc> block_uses;
  const auto declare_function = [&](ast::NameId name, ast::QualType type, u32 token) -> const ast::DeclSema* {
    if (linked_object(name) || functions.lookup(name)) return nullptr;
    const auto group = block_functions.declare({name, {type, {source_item, token}}, ast::Storage::extern_});
    if (!group) return nullptr;
    if (const auto prior = block_declarations.find(name); prior != block_declarations.end()) return &prior->second;
    const ast::DeclSema decl{function_entity(name, *group), type, ast::DeclKind::function, group->linkage,
        ast::Storage::extern_, ast::Access::none, sema::decl_flag::lang_c, in.intern_seq(std::span<const ast::NodeId>{}),
        ast::NodeId::none, ast::ConstId::none, ast::NodeId::none, in.intern_seq(std::span<const ast::ParamSema>{}),
        in.intern_seq(std::span<const ast::TemplateParamSema>{})};
    return &block_declarations.emplace(name, decl).first->second;
  };
  const auto declare_extern = [&](ast::NameId name, ast::QualType type, u32 token) -> std::optional<ast::DeclRef> {
    if (functions.lookup(name) || block_declarations.contains(name)) return std::nullopt;
    if (!linked_object(name)) block_only.insert(name);
    auto& object = declare_object(name, type, ast::Linkage::external, token);
    if (object.first_token == token && types.is_array(type)) object.first_bound = token;
    return ast::DeclRef{{in.canonical(object.type), ast::ValueCategory::lvalue, 0}, object.entity};
  };
  const auto register_entity = [&](sema::EntityRec record) {
    if (bind_entity) return (*bind_entity)(std::move(record));
    return sema::Entities(in, types).identity(record);
  };
  const auto alias_owner = ast::mix(ast::seed("ycxx.c23.ordinary.file_type_alias"), owner);
  const auto bind_alias = [&](ast::NameId name, ast::QualType type) {
    // A resident world keeps immutable alias targets. Scope identity
    // includes the canonical type so a bound or target edit cannot reuse it.
    const auto canonical = in.canonical(type);
    const auto scope = register_entity({.kind = sema::EntityKind::namespace_, .name = in.names.intern(""),
        .lang = ast::LangLinkage::c, .linkage = ast::Linkage::none, .head = ast::mix(alias_owner, in.types.fp(canonical))});
    return register_entity({.kind = sema::EntityKind::type_alias, .name = name,
        .type = canonical, .lang = ast::LangLinkage::c, .linkage = ast::Linkage::none, .scope = scope});
  };
  const auto object_location = [&](ast::NameId name) -> std::optional<ast::Loc> {
    if (const auto* object = find_object(name)) return ast::Loc{source_item, object->first_token};
    return std::nullopt;
  };
  std::unordered_map<ast::NameId, FileScopeEnumeratorSource> enumerator_names;
  const auto lookup_enumerator = [&](ast::NameId name) -> std::optional<ast::Loc> {
    const auto found = enumerator_names.find(name);
    if (found == enumerator_names.end()) return std::nullopt;
    return ast::Loc{source_item, found->second.token};
  };
  const auto enumerator_lookup = [&](std::vector<std::pair<u32, u32>>* references) {
    return [&, references](ast::NameId name, u32 use) -> std::optional<IntEnumerator> {
      const auto found = enumerator_names.find(name);
      if (found == enumerator_names.end()) return std::nullopt;
      if (references) references->emplace_back(use, found->second.token);
      return IntEnumerator{found->second.value, found->second.type};
    };
  };
  const auto initializer_enumerator = enumerator_lookup(nullptr);
  const auto assertion_enumerator = enumerator_lookup(&result.assertion_enumerators);
  const auto member_enumerator = enumerator_lookup(&result.member_bound_enumerators);
  const auto body_enumerator = enumerator_lookup(&result.body_enumerators);
  const auto prior_ordinary = [&](ast::NameId name) -> std::optional<ast::Loc> {
    if (const auto existing = lookup_enumerator(name)) return existing;
    if (const auto alias = typedefs.find(name); alias != typedefs.end()) return alias->second.at;
    if (const auto function = functions.lookup(name)) return function->first.at;
    return object_location(name);
  };
  // N3096 §§6.2.1, 6.2.3, 7.16/4. Allow the ABI type only in file
  // declaration specifiers. A visible ordinary name hides the builtin.
  const auto file_typedef = [&](u32 token) -> std::optional<ast::QualType> {
    const auto name = name_at(token);
    if (const auto found = typedefs.find(name); found != typedefs.end()) return found->second.type;
    if (builtin_va_list && in.names.spelling(name) == "__builtin_va_list" && !prior_ordinary(name))
      return builtin_va_list;
    return std::nullopt;
  };
  const auto lookup_object = [&](ast::NameId name) -> std::optional<ast::DeclRef> {
    const auto* object = find_object(name);
    if (!object) return std::nullopt;
    return ast::DeclRef{{in.canonical(object->type), ast::ValueCategory::lvalue, 0}, object->entity};
  };
  std::vector<std::pair<ast::NameId, u32>> internal_function_uses;
  const auto note_function_use = [&](ast::NameId name, u32 token, ast::Linkage linkage) {
    if (block_declarations.contains(name) && !functions.lookup(name))
      block_uses.try_emplace(name, ast::Loc{source_item, token});
    functions.note_use(name, {source_item, token});
    if (linkage == ast::Linkage::internal) internal_function_uses.emplace_back(name, token);
  };
  // N3096 §6.2.7/4. A use captures the current composite. Updating
  // lookup never mutates a prior call or the written definition.
  std::unordered_map<ast::NameId, ast::DeclSema> composite_functions;
  const auto prior_function = [&](ast::NameId callee) -> const ast::DeclSema* {
    if (const auto it = composite_functions.find(callee); it != composite_functions.end()) return &it->second;
    const auto prior = functions.lookup(callee);
    if (!prior) return nullptr;
    const auto site = prior->first_enum_component.value_or(prior->first);
    const auto after = std::ranges::upper_bound(result.functions, site.at.offset, {}, &FileScopeFunction::begin);
    return &std::prev(after)->declaration;
  };
  const auto callback_object = [&](ast::QualType type) {
    return ast::is_pointer(in, type) && ast::is_function(in, ast::pointee_of(in, type));
  };
  IntCallContext file_scope{.lookup_typedef = lookup_typedef, .lookup_object = lookup_object,
                                   .compatibility = compatibility, .warn = warn};
  // N3096 §§6.2.1/7, 6.5.3.4, 6.6, 6.7.10/12. Scalars and array
  // elements see the completed declarator, including its type in sizeof.
  // Only the list context needs element-specific syntax diagnostics.
  const auto file_scalar = [&](ast::QualType type, ScalarInitializerRange range, bool element,
                               const StaticLiteral* literal = nullptr)
      -> std::expected<ast::ConstId, TranslationUnitError> {
    if (range.empty_braces()) return static_scalar_zero(in, target, type);
    auto first = range.begin;
    const auto end = range.end;
    if (end - first > ast::max_node_index / 8) return failure(first, unsupported_object_initializer);
    auto scope = file_scope;
    scope.static_literal = literal;
    // N3096 §§6.6, 6.7.10. Scalar clauses and designator indices
    // see the same previously declared enumeration constants.
    scope.lookup_enumerator.emplace(initializer_enumerator);
    if (callback_object(type)) {
      // N3096 §§6.3.2.1/4, 6.5.3.2, 6.6. For a single function
      // designator, &f and decay of f denote the same address. Check
      // the signature and record the use at f through callback_designator.
      // N3096 §6.3.2.3/3. A zero-valued enumerator is a null
      // pointer constant. Taking its address is never equivalent.
      if (end - first == 2 && kind(first) == amp && kind(first + 1) == identifier) {
        scope.lookup_enumerator.reset();
        ++first;
      }
      if (end - first == 1 && kind(first) == identifier) {
        scope.lookup = prior_function;
        scope.note_use = note_function_use;
      }
    }
    auto value = evaluate_scalar(type, first, end, scope);
    if (value) return *value;
    auto& error = value.error();
    const auto* problem = std::get_if<IntExpressionProblem>(&error.problem);
    if (!problem) {
      const auto* body = std::get_if<IntReturnBodyProblem>(&error.problem);
      return failure(error.token, ObjectInitializerError{std::move(error.detail),
          body && *body == IntReturnBodyProblem::nonconstant_address_initializer});
    }
    if (element) {
      using enum IntExpressionProblem;
      if (*problem == invalid_integer_constant) return failure(error.token, invalid_object_initializer_literal);
      if (*problem == unsupported_integer_constant) return failure(error.token, unsupported_array_initializer_literal);
      if (*problem == unsupported_literal_type) return failure(error.token, unsupported_static_const_array_initializer);
      if (*problem == unsupported_token && error.token > first && kind(error.token) == int_lit)
        return failure(error.token, expected_array_initializer_separator);
    }
    return failure(error.token, invalid_constant_operand(*problem) ? invalid_object_initializer
                                                                 : unsupported_object_initializer);
  };
  // N3096 §6.7.10. Only an array still incomplete after composition
  // takes its bound from the initializer. Earlier uses keep their type.
  const auto infer_extent = [&](FileScopeIntObject& object, u32 name_token, ast::u64 extent) {
    if (object.first_bound) return;
    object.type = types.array(types.rec(object.type).inner, extent);
    object.first_bound = name_token;
  };
  // Fixed internal read-only arrays pay for their image at the first
  // complete declaration, even without an initializer. Other dense arrays
  // pay for image bytes and element handles together as the extent emerges.
  const auto charge_image = [&](ast::QualType type) {
    const auto layout = types.fixed_scalar_placement(type);
    if (!layout || layout->size > remaining_table_bytes) return false;
    remaining_table_bytes -= layout->size;
    return true;
  };
  const auto element_bytes = [&](ast::QualType element) {
    return sema::scalar_placement(target, types.rec(element))->size;
  };
  const auto initializer_bytes = [&](const FileScopeIntObject& object) -> ast::u64 {
    const auto element = types.innermost_array_element(object.type);
    if (object.first_bound && object.linkage == ast::Linkage::internal && ast::cv_of(element) == ast::Cv::const_)
      return 0;
    return element_bytes(element);
  };
  const auto file_designator = [&](u32& next, ast::u64 count, ast::u64 limit, lex::Tk continuation)
      -> std::expected<ArrayDesignator, TranslationUnitError> {
    auto scope = file_scope;
    scope.lookup_enumerator.emplace(initializer_enumerator);
    const auto selected = array_designator(in, target, region, source_item, next, u32(tokens.size() - 1),
        std::nullopt, scope, count, limit, continuation, IntReturnBodyProblem::dense_static_array_initializer_too_large);
    if (selected) return *selected;
    const auto& error = selected.error();
    const auto* problem = std::get_if<IntReturnBodyProblem>(&error.problem);
    if (problem) {
      using P = IntReturnBodyProblem;
      switch (*problem) {
        case P::expected_array_designator_close: return failure(error.token, expected_array_designator_close);
        case P::expected_array_designator_equal: return failure(error.token, expected_array_designator_equal);
        case P::negative_array_designator: return failure(error.token, negative_array_designator);
        case P::array_designator_out_of_bounds: return failure(error.token, array_designator_out_of_bounds);
        case P::dense_static_array_initializer_too_large: return failure(error.token, dense_array_initializer_too_large);
        default: break;
      }
    }
    return failure(error.token, expected_array_designator_index);
  };

  const auto static_array_list = [&](this auto&& parse, FileScopeIntObject& object, u32 name_token, u32& next,
                                     ast::QualType type, bool nested, ast::ConstId prior)
      -> std::expected<ast::ConstId, TranslationUnitError> {
    const bool braced = kind(next) == l_brace;
    const auto open = next;
    const auto array = types.rec(type);
    const bool rows = types.is_array(array.inner);
    const auto bytes = initializer_bytes(object);
    const auto base = ast::builtin_of(in, array.inner);
    if (base && sema::ordinary_string_element(*base) && kind(next + braced) == string_lit) {
      // N3096 §§6.4.5, 6.7.10/15. A literal initializes the entire
      // character row. Nested rows already have storage and a bound.
      if (braced) ++next;
      const auto end = ordinary_string_end(region, next);
      if (!end) return failure(next, unsupported_string_array_initializer);
      const auto& units = region.literal(tokens[next]).units;
      const auto extent = units.size() + 1;
      if (!nested && !object.first_bound) {
        if (extent > ast::max_array_bytes(target, compatibility)) return failure(next, object_array_bound_too_large);
        infer_extent(object, name_token, extent);
        type = object.type;
      }
      const auto bound = types.rec(type).bound;
      if (!sema::string_initializer_count(extent, bound, sema::StringTerminator::if_room))
        return failure(next, string_array_too_short);
      if (!nested && !charge_dense_initializer(remaining_table_bytes, bound, bytes))
        return failure(next, dense_array_initializer_too_large);
      next = *end;
      if (braced) {
        if (kind(next) == comma) ++next;
        if (kind(next) != r_brace) return failure(next, unsupported_string_array_initializer);
        ++next;
      }
      if (!nested && !declarator_end(next)) return failure(next, unsupported_string_array_initializer);
      return static_string_array(in, target, type, units);
    }
    if (!braced && !nested) return failure(next, unsupported_static_const_array_initializer);
    if (!nested && object.first_bound && !charge_static_array(in, target, remaining_table_bytes, type, bytes))
      return failure(next, dense_array_initializer_too_large);
    const auto element = ast::without_cv(array.inner);
    auto elements = initial_row_values(in, braced, prior);
    // N3096 §6.7.10/17–24. A designator can select an earlier
    // element even when the preceding position was the last one.
    const auto count = nested || object.first_bound ? array.bound : 0;
    u32 cursor = 0;
    if (braced) ++next;
    while (!array_list_end(kind(next), kind(next + 1), braced, cursor, count)) {
      if (cursor) {
        if (kind(next) != comma) return failure(next, expected_array_initializer_separator);
        ++next;
        if (kind(next) == r_brace) break;
      }
      const bool designated = kind(next) == l_square;
      bool chained = false;
      const auto index_at = designated ? next + 1 : open;
      if (designated) {
        const auto limit = count ? count : ast::max_array_bytes(target, compatibility) / bytes;
        const auto selected = file_designator(next, count, limit, rows ? l_square : eof);
        if (!selected) return std::unexpected(selected.error());
        cursor = selected->index;
        chained = selected->chained;
      }
      const auto first = next;
      if ((kind(first) == l_square && !chained) || kind(first) == period)
        return failure(first, unsupported_static_const_array_initializer);
      if (rows) {
        if (count && cursor == count) return failure(first, excess_array_initializer_elements);
        if (kind(first) == r_brace || kind(first) == comma) return failure(first, expected_array_initializer_element);
        if (!prepare_static_row(in, target, compatibility, elements, cursor, count, remaining_table_bytes, array.inner, bytes))
          return failure(designated ? index_at : first, dense_array_initializer_too_large);
        if (braced && elements[cursor] != ast::ConstId::none) {
          if (!charge_static_array(in, target, remaining_table_bytes, array.inner, 0))
            return failure(first, dense_array_initializer_too_large);
        }
        const auto row = parse(object, name_token, next, array.inner, true, elements[cursor]);
        if (!row) return std::unexpected(row.error());
        elements[cursor++] = *row;
        continue;
      }
      const auto range = scalar_initializer_range(tokens, first);
      if (!range) return failure(range.error(), unsupported_static_const_array_initializer);
      next = range->next;
      if (first == next || (range->begin + 1 == range->end &&
                            (kind(range->begin) == plus || kind(range->begin) == minus)))
        return failure(range->end, expected_array_initializer_element);
      const auto after = kind(next);
      if (after != comma && after != r_brace) return failure(next, expected_array_initializer_separator);
      if (count && cursor == count) return failure(first, excess_array_initializer_elements);
      if (!prepare_static_element(elements, cursor, count, remaining_table_bytes, bytes))
        return failure(index_at, dense_array_initializer_too_large);
      const auto value = file_scalar(element, *range, true);
      if (!value) return std::unexpected(value.error());
      elements[cursor++] = *value;
    }
    if (braced) ++next;
    if (!nested) {
      if (!declarator_end(next)) return failure(next, expected_array_initializer_end);
      infer_extent(object, name_token, elements.size());
      type = object.type;
    }
    return complete_static_array(in, target, type, elements);
  };
  enum class ArraySite { object, alias, member };
  const auto fixed_array = [&](ast::QualType element, u32& next, ArraySite site, bool rows = false, u32 rank = 0,
                               ast::Placed* field = nullptr, const IntCallContext* block = nullptr,
                               std::optional<u32> member_name = std::nullopt)
      -> std::expected<ast::QualType, TranslationUnitError> {
    // N3096 §§6.2.1, 6.6, 6.7.6.2. The bound precedes the new
    // binding. Check the original signed value before forming the
    // shared size_t extent. Only objects incur a storage charge.
    const bool alias = site == ArraySite::alias;
    const bool member = site == ArraySite::member;
    const auto unsupported = alias ? unsupported_array_typedef_bound
                                   : member ? unsupported_member_array_bound : unsupported_object_array_bound;
    std::vector<ast::ConstId> extents;
    ast::u64 elements = 1;
    // N3096 §§6.7.6.2, 6.7.8. A typedef can supply the complete inner row.
    rank += types.array_rank(element);
    // A field supplies its complete element placement, including any
    // tail padding that contributes to the stride (N3096 §6.2.5/25).
    const auto layout = field ? std::optional{*field} : types.fixed_scalar_placement(element);
    do {
      if (rank + extents.size() >= max_fixed_array_rank)
        return failure(next, alias ? unsupported_typedef_declarator : unsupported_declarator);
      const u32 open = next++;
      if (kind(next) == r_square) {
        if (member) return failure(open, extents.empty() ? unsupported_flexible_member : unsupported_member_array_bound);
        return failure(open, alias ? expected_array_typedef_bound : unsupported_object_array_bound);
      }
      const u32 start = next;
      if (!scan_array_bound(tokens, next)) {
        if (member) return failure(next, expected_member_array_close);
        return failure(next, alias ? expected_array_typedef_close_bracket : unsupported_object_array_bound);
      }
      // Limit draft nodes as for static assertions. The nesting limit
      // alone does not bound a wide, balanced expression.
      if (next - start > ast::max_node_index / 8) return failure(start, unsupported);
      // N3096 §§6.6/7–8, 6.7.2.1/11, 6.7.6.2/1–4. A visible
      // enumerator supplies a constant, even when a field shares its name.
      // The body context sees local enumerators and hiding declarations.
      // A file enumerator of the same name must not supply the bound.
      auto scope = block ? *block : file_scope;
      if (member && !block) scope.lookup_enumerator = LookupIntEnumerator{member_enumerator};
      else if (!block) scope.lookup_enumerator = LookupIntEnumerator{initializer_enumerator};
      // N3096 §6.7.2.1/11. Even a pointer with fixed placement may
      // have variably modified type. Resolve a lone parameter in
      // lexical scope before interpreting the bound as a constant.
      if (member_name && block && block->find_slot && next == start + 1 && kind(start) == identifier) {
        const auto slot = (*block->find_slot)(name_at(start));
        if (slot && *slot < block->locals.size()) {
          const auto& local = block->locals[*slot];
          if ((local.flags & sema::local_flag::parameter) && admitted_integer_object(in, local.type))
            return failure(*member_name, variably_modified_member);
        }
      }
      auto bound = evaluate_scalar(std::nullopt, start, next, scope);
      if (!bound) {
        const auto at = bound.error().token;
        if (member && !bound.error().detail.empty())
          return failure(at, MemberArrayBoundEvaluationError{std::move(bound.error().detail)});
        if (alias && kind(at) == identifier && !prior_ordinary(name_at(at)))
          return failure(at, undeclared_array_typedef_bound_name);
        return failure(at, unsupported);
      }
      if (!layout) return failure(open, alias ? unsupported_array_typedef_element : unsupported_declarator);
      const auto count = fixed_array_count(in, target, compatibility, *bound, layout->size * elements);
      if (!count) {
        if (count.error() == ArrayBoundProblem::nonpositive)
          return failure(start, alias ? nonpositive_array_typedef_bound : invalid_object_array_bound);
        return failure(start, alias ? array_typedef_bound_too_large : object_array_bound_too_large);
      }
      elements *= *count;
      if (field) {
        *field = ast::array_placed(*layout, elements, ast::max_array_bytes(target, compatibility));
        if (field->overflow) return failure(start, object_array_bound_too_large);
      }
      extents.push_back(*bound);
      ++next;
    } while (rows && (!member || extents.size() < 2) && kind(next) == l_square);
    for (auto bound : extents | std::views::reverse) element = ast::array_of(in, target, element, bound);
    return element;
  };
  // N3096 §§6.2.3, 6.7.2.1, 6.7.2.3. Tags are independent of
  // ordinary names. A tagless definition is anchored by its sole typedef.
  struct MemberBinding { u32 ordinal, token; };
  struct CompleteRecord {
    std::size_t index;  // Within the owning record list, used for tagged redeclarations.
    ast::Placed placement;
    u32 depth;
    bool union_;
    StructureCopyLimits copy_limits;
    // A promoted name selects the physical enclosing field. Its
    // leaf ordinal belongs to that child's own completed definition.
    std::unordered_map<ast::NameId, MemberBinding> ordinals;
    std::vector<ast::u64> offsets;
    // The index of an inline definition is relative to its owner.
    // Indices survive growth of the translation unit's record vector.
    std::optional<ast::EntityId> enclosing{};
  };
  // Completion belongs to this revision and source position. Tags and
  // typedefs name the same nominal entity, including after a forward.
  std::unordered_map<ast::EntityId, CompleteRecord> completed;
  const auto record_source = [&](this auto&& source, const CompleteRecord& definition) -> const FileScopeRecord& {
    if (definition.enclosing)
      return source(completed.at(*definition.enclosing)).inline_records[definition.index];
    return result.records[definition.index];
  };
  // N3096 §§6.7.2.1/20, 6.7.10. The declared record retains its
  // flexible member and padded extent. Only the fixed prefix supplies
  // initializer slots. A union containing such a record has no tail itself.
  const auto initializer_fields = [&](const CompleteRecord& definition) {
    auto fields = std::span<const RecordMember>(record_source(definition).members);
    if (definition.copy_limits.flexible && !definition.union_) fields = fields.first(fields.size() - 1);
    return sema::positional_fields(fields, definition.union_);
  };
  struct FileTag {
    ast::EntityId entity;
    u32 first;
    lex::Tk key;
    std::optional<std::size_t> enum_index{};  // Index in result.enums, stable across insertions.
  };
  std::unordered_map<ast::NameId, FileTag> file_tags;
  // N3096 §§6.2.3/1, 6.7.2.3/1–6. One namespace for all tag kinds.
  // A mismatched use cannot introduce or complete a second type.
  const auto conflicting_tag = [&](u32 keyword) -> std::optional<ast::Loc> {
    const auto key = kind(keyword);
    if ((key != kw_struct && key != kw_union && key != kw_enum) || kind(keyword + 1) != identifier)
      return std::nullopt;
    const auto prior = file_tags.find(name_at(keyword + 1));
    if (prior == file_tags.end() || key == prior->second.key) return std::nullopt;
    return ast::Loc{source_item, prior->second.first};
  };
  const auto record_key = [&](ast::NameId name, bool tagged, bool is_union, ast::Fp128 scope) {
    // A layout edit preserves nominal identity. Changing the record
    // kind does not, even if the same spelling still names the tag.
    const auto domain = tagged ? ast::seed(is_union ? "ycxx.c23.union_tag" : "ycxx.c23.struct_tag")
                               : ast::seed(is_union ? "ycxx.c23.unnamed_union" : "ycxx.c23.unnamed_struct");
    return ast::mix(ast::mix(domain, scope), in.names.fp(name));
  };
  const auto record_entity = [&](ast::NameId name, bool tagged, bool is_union = false,
                                 std::optional<ast::Fp128> parent = {}) {
    const auto key = record_key(name, tagged, is_union, parent.value_or(owner));
    return register_entity({.kind = sema::EntityKind::class_, .name = tagged ? name : in.names.intern(""),
        .lang = ast::LangLinkage::c, .linkage = ast::Linkage::none, .head = key});
  };
  // N3096 §6.7.2.3. Bind the tag at its first appearance. Completion
  // changes this analysis's layout, never the immutable nominal entity.
  // Track the nominal kind even through ordinary alias chains and
  // before completion, when there is no layout to consult.
  std::unordered_map<ast::EntityId, lex::Tk> named_records;
  const auto bind_tag = [&](u32 token) -> FileTag& {
    const auto name = name_at(token);
    if (const auto prior = file_tags.find(name); prior != file_tags.end()) return prior->second;
    const auto key = kind(token - 1);
    const auto entity = record_entity(name, true, key == kw_union);
    named_records.emplace(entity, key);
    return file_tags.emplace(name, FileTag{entity, token, key}).first->second;
  };

  const auto publish_forward = [&](u32 keyword, const FileTag& tag) {
    if (tag.first == keyword + 1)
      result.records.push_back({types.class_type(tag.entity), ast::EntityId::none, keyword, tag.first, {}, tag.first, 0,
                                tag.key == kw_union});
  };
  // N3096 §§6.7/3, 6.7.8. Only a new ordinary binding contributes
  // an anchor. A tagless definition always introduces a distinct type,
  // even when recovery would intern it under the same alias spelling.
  bool earlier_alias_published = false;
  const auto declare_alias = [&](u32 token, ast::QualType type, bool tagless = false, bool va_list_alias = false)
      -> std::expected<ast::EntityId, TranslationUnitError> {
    const auto name = name_at(token);
    if (const auto prior = lookup_enumerator(name)) return failure(token, enumerator_name_conflict, prior);
    if (const auto function = functions.lookup(name))
      return failure(token, ordinary_name_conflict, function->first.at);
    if (const auto object = object_location(name)) return failure(token, object_name_conflict, object);
    if (const auto prior = typedefs.find(name); prior != typedefs.end()) {
      if (tagless || !in.same_type(prior->second.type, type))
        return failure(token, conflicting_typedef_type, prior->second.at);
      if (!va_list_alias || prior->second.va_list_alias) return ast::EntityId::none;
      // On a pointer ABI an earlier ordinary pointer synonym may be
      // compatible. Publish it at its original site and retain the guard.
      token = prior->second.at.offset;
      type = in.types.get<ast::STypedef>(prior->second.type).type;
      earlier_alias_published = true;
    }
    const bool factory = ast::is_pointer(in, type) && ast::is_function(in, ast::pointee_of(in, type)) &&
        types.is_class(in.types.get<ast::TFunction>(in.canonical(ast::pointee_of(in, type))).ret);
    const bool standalone = factory || va_list_alias || ast::is_array(in, type) || types.is_enum(type) || ast::is_function(in, type);
    const bool published = standalone || types.is_class(type) || record_pointer(in, type);
    const auto entity = published ? bind_alias(name, type)
        : in.entities.add<ast::EntityId>(ast::mix(alias_owner, in.names.fp(name)));
    const auto alias = in.intern_type(ast::STypedef{type, entity});
    typedefs.insert_or_assign(name, TypedefBinding{alias, {source_item, token}, va_list_alias});
    if (standalone) result.standalone_aliases.push_back({name, alias, entity, token});
    return entity;
  };
  // N3096 §6.7.2.2. Record representation separately from nominal
  // identity. Fixed tags are complete from the first declaration.
  struct EnumInteger {
    ast::QualType compatible;
    bool tagless;
    bool fixed = false;
  };
  std::unordered_map<ast::EntityId, EnumInteger> enum_integers;
  const auto compatible_integer = [&](ast::QualType type, bool allow_fixed) -> std::optional<ast::QualType> {
    if (!types.is_enum(type)) return std::nullopt;
    const auto found = enum_integers.find(types.enum_of(type));
    if (found == enum_integers.end() || (found->second.fixed && !allow_fixed)) return std::nullopt;
    return found->second.compatible;
  };
  const auto enum_integer = [&](ast::QualType type) { return compatible_integer(type, false); };
  // The type of a stored integer is independent of which enum
  // representations the direct function ABI currently admits.
  const auto object_integer = [&](ast::QualType type) { return compatible_integer(type, true); };
  const auto direct_integer = [&](ast::QualType type) -> std::optional<ast::QualType> {
    auto rep = object_integer(type);
    if (rep == types.builtin(ast::Builtin::short_) || rep == types.builtin(ast::Builtin::int_) ||
        rep == types.builtin(ast::Builtin::unsigned_int)) return rep;
    return std::nullopt;
  };
  // §6.7.6.3. Direct short parameters and results do not extend
  // the supported pointer, object composite or local enum forms.
  const auto signature_integer = [&](ast::QualType type) {
    auto rep = direct_integer(type);
    return rep == types.builtin(ast::Builtin::short_) ? std::nullopt : rep;
  };
  // N3096 §§6.2.3, 6.7.2.3. Fields, results and local declarations
  // share tag lookup. Each context checks the compatible type separately.
  const auto visible_enum = [&](u32 token) -> std::optional<EnumTag> {
    const auto tag = file_tags.find(name_at(token));
    if (tag == file_tags.end() || tag->second.key != kw_enum) return std::nullopt;
    const auto& entry = result.enums[*tag->second.enum_index];
    result.enum_tag_uses.emplace_back(token, tag->second.first);
    return EnumTag{entry.type, *entry.record.underlying, entry.record.fixed};
  };
  file_scope.enum_tag = visible_enum;
  file_scope.object_integer = object_integer;
  file_scope.lookup_enum_integer = enum_integer;
  const auto enum_call = [&](ast::NameId name, ast::QualType type) {
    const auto group = functions.lookup(name);
    // N3096 §§6.5.2.2, 6.5.16.1. A named formal has the same
    // argument conversions as a tagless enum with that representation.
    // Result conversions and mixed prototype checks remain separate.
    return EnumCallResult{
        group && ast::cv_of(type) == ast::Cv::none ? direct_integer(type) : std::nullopt,
        group && group->first_distinct && !signed_integer_signature(in, group->visible.type, signature_integer)
            ? std::optional{group->first_distinct->at.offset} : std::nullopt};
  };
  const bool native_layout = target.triple == ast::x86_64_linux.triple || target.triple == ast::aarch64_linux.triple ||
                             target.triple == ast::aarch64_darwin.triple;
  const auto named_record_kind = [&](ast::QualType type) -> std::optional<lex::Tk> {
    if (!types.is_class(type)) return std::nullopt;
    const auto tag = named_records.find(types.class_of(type));
    if (tag == named_records.end()) return std::nullopt;
    return tag->second;
  };
  // Tags identify incomplete structures too. A tagless typedef
  // supplies its nominal referent through the completed record.
  const auto struct_referent = [&](ast::QualType type, bool allow_tagless) {
    if (const auto key = named_record_kind(type)) return *key == kw_struct;
    if (!allow_tagless || !types.is_class(type)) return false;
    const auto record = completed.find(types.class_of(type));
    return record != completed.end() && !record->second.union_;
  };
  const auto read_alignment = [&](u32& next, LookupIntEnumerator lookup, const IntCallContext* block = nullptr)
      -> std::expected<FileScopeObjectAlignment, TranslationUnitError> {
    const u32 keyword = next++;
    if (!native_layout) return failure(keyword, unsupported_aligned_object);
    if (kind(next) != l_paren) return failure(next, expected_alignment_open_paren);
    const u32 begin = ++next;
    u32 depth = 0;
    for (;; ++next) {
      const auto token = kind(next);
      if (token == r_paren && depth == 0) break;
      if (token == eof || token == semi || token == r_brace)
        return failure(next, expected_alignment_close_paren);
      if (token == l_brace)
        return failure(next, depth == 0 ? expected_alignment_close_paren : unsupported_alignment_operand);
      if (token == l_paren) ++depth;
      if (token == r_paren) --depth;
    }
    const u32 end = next++;

    // Resolve the bounded builtin type-name form directly as alignof(type).
    // Both forms specify a requirement for this declaration (N3096 §6.7.5/3,6–7,
    // N3220 §6.7.6/3,6–7).
    constexpr u32 max_alignment = 32;  // verified static placement on the native ELF and Mach-O paths
    BuiltinSpecifiers operand;
    u32 after_type = begin;
    while (after_type < end && operand.add(kind(after_type), after_type)) ++after_type;
    if (after_type != begin) {
      if (after_type != end) return failure(after_type, unsupported_alignment_operand);
      const auto type = operand.resolve(in);
      if (!type) return failure(type.error().token, type.error());
      if (!*type || !ast::builtin_of(in, **type)) return failure(begin, unsupported_alignment_operand);
      const auto builtin = *ast::builtin_of(in, **type);
      if (builtin == ast::Builtin::void_) return failure(begin, invalid_alignment_type);
      const auto bytes = target[builtin].align;
      if (bytes == 0) return failure(begin, unsupported_alignment_operand);
      if (bytes > max_alignment) return failure(begin, unsupported_alignment_value);
      return FileScopeObjectAlignment{bytes, keyword};
    }
    if (begin == end) return failure(begin, unsupported_alignment_operand);
    if (end - begin > ast::max_node_index / 8) return failure(begin, unsupported_alignment_operand);
    // N3096 §§6.2.1, 6.7.5. An alignment operand sees the same
    // lexical bindings as an array bound in the same declaration.
    auto scope = block ? *block : file_scope;
    if (!block) scope.lookup_enumerator = lookup;
    const auto value = evaluate_scalar(std::nullopt, begin, end, scope);
    if (!value) return failure(value.error().token, unsupported_alignment_operand);
    if (!in.values.is<ast::VInt>(*value)) return failure(begin, unsupported_alignment_operand);
    const auto type = ast::builtin_of(in, in.values.get<ast::VInt>(*value).type);
    if (!type || !ast::is_integral(*type)) return failure(begin, unsupported_alignment_operand);

    // Check the typed value before narrowing it. Zero is a written specifier
    // with no placement effect. A supported nonzero value is a power of two.
    const auto bits = ast::int_bits(in, *value);
    const bool positive_power = bits.hi != 0 ? bits.lo == 0 && std::has_single_bit(bits.hi)
                                             : std::has_single_bit(bits.lo);
    if ((ast::is_signed(target, *type) && ast::is_negative(bits)) ||
        (!ast::wide::is_zero(bits) && !positive_power))
      return failure(begin, invalid_alignment_value);
    if (bits.hi != 0 || bits.lo > max_alignment) return failure(begin, unsupported_alignment_value);
    return FileScopeObjectAlignment{u32(bits.lo), keyword};
  };
  const auto same_field = [&](const RecordMember& a, const RecordMember& b) {
    return a.name == b.name && a.bit_width == b.bit_width &&
           a.written_alignment == b.written_alignment && in.same_type(a.type, b.type);
  };
  // Distinguish repeated tagless definitions even when both claim
  // the same object name. Unrelated names do not shift this ordinal.
  std::unordered_map<ast::NameId, u32> unnamed_object_ordinals;
  const auto file_record_definition = [&](u32 keyword) {
    return (kind(keyword) == kw_struct || kind(keyword) == kw_union) &&
           kind(keyword + (kind(keyword + 1) == identifier ? 2 : 1)) == l_brace;
  };
  const auto record_definition = [&](this auto&& parse, u32& pos, u32 keyword,
                                     std::vector<FileScopeRecord>& records, std::optional<ast::Fp128> parent,
                                     const auto& function_type, const IntCallContext* block = nullptr,
                                     ast::QualType* object_base = nullptr, u32 inline_depth = 1,
                                     std::optional<std::function_ref<void(u32)>> introduce_tag = std::nullopt)
      -> std::expected<void, TranslationUnitError> {
    const bool has_alias = keyword != pos;
    const bool is_union = kind(keyword) == kw_union;
    const bool tagged = kind(keyword + 1) == identifier;
    // Member declarations can insert more tags. Rehashing file_tags
    // preserves pointers to its elements ([unord.req]).
    const auto* binding = tagged ? &bind_tag(keyword + 1) : nullptr;
    pos = keyword + (tagged ? 3 : 2);
    if (!region.possibly_packed.empty() || region.has_clang_attribute_pragma)
      return failure(keyword, unsupported_record_layout);
    std::vector<RecordMember> members;
    std::vector<FileScopeRecord> children;
    std::optional<ast::Fp128> child_scope;
    std::vector<ast::Placed> placements;
    bool flexible = false;
    std::vector<sema::UnnamedBitFieldRec> padding;
    std::optional<u32> first_padding;
    u32 depth = 1;
    std::unordered_map<ast::NameId, MemberBinding> names;
    while (kind(pos) != r_brace) {
      // N3096 §6.7.2.1. The underlying member supplies its type site,
      // including for an inline record introduced after a macro.
      skip_extension_markers(pos);
      if (kind(pos) == r_brace) return failure(pos - 1, unsupported_record_member);
      const u32 start = pos;
      BuiltinSpecifiers specs;
      // N3096 §§6.2.3, 6.7.2.1, 6.7.8. Resolve an ordinary typedef
      // only until the type is known. The member can reuse that spelling.
      auto type_site = start;
      bool explicit_signed = false;
      std::optional<FileScopeObjectAlignment> alignment;
      for (;;) {
        if (kind(pos) == kw_alignas) {
          const auto request = read_alignment(pos, LookupIntEnumerator{member_enumerator}, block);
          if (!request) return std::unexpected(request.error());
          if (request->bytes > 16) return failure(request->token, unsupported_record_layout);
          if (!alignment || request->bytes > alignment->bytes) alignment = *request;
          continue;
        }
        if (!(block ? specs.add(kind(pos), pos) : specs.add(kind(pos), pos, LookupTypedef{declared_typedef}))) break;
        if (kind(pos) == identifier) type_site = pos;
        if (kind(pos) == kw_signed) explicit_signed = true;
        ++pos;
      }
      const auto type = specs.resolve(in);
      if (!type) return failure(type.error().token, type.error());
      std::optional<ast::Placed> placement;
      // N3096 §6.7.2.3 example 4. An unseen structure tag on a
      // pointer member belongs to the enclosing block. A visible
      // tag, including an explicit inner forward, wins unchanged.
      const bool tagless_field = (kind(pos) == kw_struct || kind(pos) == kw_union) && kind(pos + 1) == l_brace;
      if (block && !*type && !tagless_field) {
        if ((kind(pos) != kw_struct && kind(pos) != kw_union) || kind(pos + 1) != identifier)
          return failure(pos, unsupported_record_member);
        if (!file_tags.contains(name_at(pos + 1))) {
          if (!introduce_tag || kind(pos) != kw_struct || kind(pos + 2) != star)
            return failure(pos, unsupported_record_member);
          (*introduce_tag)(pos);
        }
      }
      std::optional<ImplicitTag> introduced_tag;
      std::optional<ast::Loc> record_declaration;
      ast::QualType member_type;
      bool allows_array = true;
      std::optional<u32> inline_record;
      if (const auto prior = conflicting_tag(pos)) return failure(pos + 1, conflicting_tag_kind, prior);
      if (tagless_field) {
        // N3096 §§6.7.2.1/2–3,15, 6.7.2.3/9. A named field owns a
        // distinct tagless type. Anchor its scope at the enclosing tag
        // or, for a tagless typedef, look ahead once for the alias.
        // The layout depth check runs after children. Bound parser
        // recursion separately before descending into another body.
        if (inline_depth >= 16) return failure(pos, record_nesting_too_deep);
        if (!parent && !tagged && !has_alias) return failure(pos, unsupported_record_member);
        // N3096 §§6.2.1, 6.7.2.3. A block tag may shadow another
        // tag with the same spelling. Use its installed nominal type
        // so forward declarations retain the same child scope.
        if (tagged && !child_scope)
          child_scope = block ? in.types.fp(types.class_type(binding->entity))
                              : record_key(name_at(keyword + 1), true, is_union, owner);
        if (*type) return failure(pos, BuiltinSpecifierError{pos, BuiltinSpecifierProblem::incompatible});
        if (!child_scope) {
          u32 after = pos;
          for (u32 braces = 1; braces; ++after) {
            if (kind(after) == eof) return failure(after, unsupported_record_member);
            if (kind(after) == l_brace) ++braces;
            if (kind(after) == r_brace) --braces;
          }
          while (kind(after) == kw_const || kind(after) == kw_volatile) ++after;
          if (parent && kind(after) == semi) {
            child_scope = record_key(in.names.intern(""), false, is_union, ast::mix(*parent, u32(records.size())));
          } else {
            if (kind(after) != identifier)
              return failure(after, parent ? unsupported_member_declarator : expected_typedef_name);
            child_scope = record_key(name_at(after), false, is_union, parent.value_or(owner));
          }
        }
        type_site = pos;
        if (auto child = parse(pos, pos, children, child_scope, function_type, block, nullptr, inline_depth + 1, introduce_tag);
            !child) return std::unexpected(child.error());
        inline_record = static_cast<u32>(children.size() - 1);
        while (kind(pos) == kw_const || kind(pos) == kw_volatile) {
          specs.add(kind(pos), pos);
          ++pos;
        }
        member_type = in.qualified(children.back().type, specs.qualifiers());
        record_declaration = ast::Loc{source_item, type_site};
      } else if (kind(pos) == kw_struct || kind(pos) == kw_union || kind(pos) == kw_enum) {
        // N3096 §§6.7.2.1/3, 6.7.2.3. By-value fields need a complete
        // type here. Reuse its placement from this analysis, never from
        // a previous revision with the same nominal identity.
        const auto keyword_at = pos++;
        if (*type) return failure(keyword_at, BuiltinSpecifierError{keyword_at, BuiltinSpecifierProblem::incompatible});
        if (kind(pos) != identifier || kind(pos + 1) == l_brace)
          return failure(keyword_at, unsupported_record_member);
        const auto tag_token = pos++;
        while (kind(pos) == kw_const || kind(pos) == kw_volatile) {
          specs.add(kind(pos), pos);
          ++pos;
        }
        if (kind(keyword_at) == kw_enum) {
          // N3096 §§6.2.3, 6.7.2.3. conflicting_tag checked the kind.
          // An ordinary enum must already have its compatible integer.
          const auto type = visible_enum(tag_token);
          if (!type) return failure(tag_token, incomplete_record_member);
          member_type = in.qualified(type->type, specs.qualifiers());
          type_site = keyword_at;
        } else if (kind(pos) == star) {
          // Implicit tag links currently support structure pointers only.
          if (kind(keyword_at) == kw_union) return failure(pos, unsupported_member_declarator);
          // N3096 §§6.2.1, 6.7.2.3. Only the pointer must be complete.
          // A previously unseen tag enters file scope at this specifier.
          const auto& pointee = bind_tag(tag_token);
          if (pointee.first == tag_token) introduced_tag = ImplicitTag{pointee.entity, tag_token};
          else result.record_type_uses.emplace_back(tag_token, pointee.first);
          member_type = in.qualified(types.class_type(pointee.entity), specs.qualifiers());
        } else {
          if (kind(pos) != identifier) return failure(pos, unsupported_member_declarator);
          const auto prior = file_tags.find(name_at(tag_token));
          if (prior == file_tags.end()) return failure(keyword_at, incomplete_record_member);
          member_type = in.qualified(types.class_type(prior->second.entity), specs.qualifiers());
          type_site = keyword_at;
          record_declaration = ast::Loc{source_item, prior->second.first};
        }
      } else {
        if (!*type) return failure(start, unsupported_record_member);
        member_type = **type;
        if (types.is_class(member_type)) {
          // N3096 §§6.7.2.1/3, 6.7.8/3. A pointer needs only the
          // existing nominal referent. Only a by-value field needs its
          // definition and a previous-site note on failure.
          if (kind(pos) != star) {
            if (kind(pos) != identifier) return failure(pos, unsupported_member_declarator);
            const auto alias = typedefs.find(name_at(type_site));
            if (alias == typedefs.end()) return failure(type_site, unsupported_record_member);
            record_declaration = alias->second.at;
            if (binding && types.class_of(member_type) == binding->entity)
              return failure(type_site, incomplete_record_member, record_declaration);
          }
        } else if (ast::is_function(in, member_type)) {
          // N3096 §§6.7.2.1/3, 6.7.6.1/1–2, 6.7.8/3. A function
          // cannot be a field, but the ordinary star below can derive
          // a pointer from the written synonym. Only the pointer has CV.
          const auto declaration = typedefs.at(name_at(type_site)).at;
          if (kind(pos) == identifier && kind(pos + 1) == semi)
            return failure(pos, function_member_type, declaration);
          if (is_union || kind(pos) != star || specs.qualifiers() != ast::Cv::none)
            return failure(start, unsupported_record_member);
          result.function_member_typedefs.push_back({type_site, declaration.offset});
          allows_array = false;
        } else if (!types.is_enum(member_type) && !ast::builtin_of(in, member_type) &&
                   !ast::is_pointer(in, member_type)) {
          return failure(start, unsupported_record_member);
        }
      }
      if (types.is_enum(member_type)) {
        // N3096 §§6.7.2.1/3, 6.7.2.2/12, 6.7.2.3/1,9. Tags and
        // typedefs use the compatible integer for placement only.
        // Preserve the nominal qualified enum in the field.
        if (is_union) return failure(start, unsupported_record_member);
        if (kind(pos) != identifier || kind(pos + 1) != semi) {
          if (kind(type_site) != kw_enum) return failure(start, unsupported_record_member);
          return failure(kind(pos) == identifier ? pos + 1 : pos, unsupported_member_declarator);
        }
        const auto integer = enum_integer(member_type);
        if (!integer) return failure(kind(type_site) == kw_enum ? type_site + 1 : start, unsupported_record_member);
        placement = types.fixed_scalar_placement(*integer);
        if (!placement) return failure(start, unsupported_record_member);
      }
      if (record_declaration) {
        const auto prior = completed.find(types.class_of(member_type));
        if (prior == completed.end()) return failure(type_site, incomplete_record_member, record_declaration);
        // N3096 §6.7.2.1/3,16. A tag and its typedef use the same
        // current placement. Union layout supplies the zero offset.
        if (is_union && !inline_record &&
            (parent || (!tagged && !has_alias) || named_record_kind(member_type) != kw_struct))
          return failure(type_site, unsupported_record_member);
        // N3096 §§6.2.3, 6.7.8. Keep the written tag or typedef
        // reference independently of the shared nominal layout.
        if (!inline_record) {
          const auto use = kind(type_site) == identifier ? type_site : type_site + 1;
          result.record_type_uses.emplace_back(use, record_declaration->offset);
        }
        // Bound the longest by-value path, even for one-byte records.
        constexpr u32 max_record_depth = 64;
        const auto& complete = prior->second;
        // N3096 §6.7.2.1/3. A union may contain a flexible structure,
        // but inherits its ban on structure and array containment.
        if (complete.copy_limits.flexible) {
          if (!is_union) return failure(type_site, flexible_record_element);
          flexible = true;
        }
        if (complete.depth >= max_record_depth) return failure(type_site, record_nesting_too_deep);
        depth = std::max(depth, complete.depth + 1);
        placement = complete.placement;
        // Only earlier complete structures, whether named by a tag or
        // a synonym, supply record elements (N3096 §§6.7.2.1/3, 6.7.8/3).
        allows_array = !is_union && !inline_record && !complete.union_;
      }
      // N3096 §§6.7.2.1/1, 6.7.6.1/1–2. Each declarator starts
      // from the shared, qualified base. Derive its own pointer before
      // computing placement, including for a scalar following a pointer.
      const auto builtin = ast::builtin_of(in, member_type);
      const bool scalar_base = builtin && (kind(type_site) != identifier || ast::is_integral(*builtin));
      // N3096 §6.7.6.1. Direct tags and record typedefs share the
      // same star parser, preserving the base and each pointer's CV.
      const u32 member_pointer_limit = types.is_class(member_type) ? max_pointer_depth : 1;
      // N3096 §6.7.8/3. A pointer typedef supplies the same complete
      // pointer type to every direct declarator, including its qualifiers.
      const bool record_links = kind(pos) == star && !record_declaration && struct_referent(member_type, true);
      const bool ordinary_list = !is_union && (!parent || (!block && scalar_base)) &&
                                 (scalar_base || ast::is_pointer(in, member_type) || record_links);
      // N3096 §6.7.2.1. Only the specifiers are shared. Derive each
      // field's pointer, width and plain-int signedness independently.
      const bool bit_field_list = ordinary_list && !parent && !block;
      for (bool after_comma = false; ; after_comma = true) {
        auto field_type = member_type;
        const auto declarator = pos;
        // A later field cannot inherit a star or use the incomplete
        // referent by value (N3096 §§6.7.2.1/3, 6.7.6.1).
        if (record_links && kind(pos) != star) return failure(pos, unsupported_member_declarator);
        // A pointer typedef already supplies the complete field type.
        if (!ast::is_pointer(in, field_type) &&
            !pointer_declarator(in, field_type, tokens, pos, RowPointers::reject, member_pointer_limit))
          return failure(declarator, unsupported_member_declarator);
        if (restrict_qualifier(kind(pos)) && ast::is_function(in, member_type))
          return failure(pos, restricted_function_pointer);
        const bool unnamed = kind(pos) == colon;
        const bool anonymous = inline_record && kind(pos) == semi;
        // The name inside (*name) belongs to the record. The prototype
        // has its own parameter scope (N3096 §§6.2.1, 6.2.3, 6.7.2.1).
        u32 token = pos;
        if (const auto group = grouped_function_pointer(tokens, pos)) {
          if (block || !group->name || is_union || after_comma || placement || (!builtin && !ast::is_pointer(in, member_type)))
            return failure(pos, unsupported_member_declarator);
          token = *group->name;
          const auto bound = function_type(pos, field_type, token, group, unsupported_member_declarator);
          if (!bound) return std::unexpected(bound.error());
          if (kind(pos) != semi) return failure(pos, unsupported_member_declarator);
          field_type = *bound;
        } else if (kind(pos) == l_paren) {
          // N3096 §§6.7.6.1–2. In (*row)[N] the bound describes
          // the pointee. Only the pointer contributes to field layout.
          const auto element = in.canonical(field_type);
          if (pos != declarator || is_union || after_comma || placement || !builtin ||
              !admitted_integer_value(in, ast::without_cv(element)))
            return failure(pos, unsupported_member_declarator);
          const auto name = object_name(in, field_type, tokens, pos);
          if (!name || !ast::is_pointer(in, field_type) || ast::pointee_of(in, field_type) != element ||
              kind(pos + 1) != l_square)
            return failure(declarator, unsupported_member_declarator);
          token = *name;
          ++pos;
          if (kind(pos + 1) == r_square) return failure(pos, unsupported_member_array_bound);
          const auto row = fixed_array(element, pos, ArraySite::member, true, 0, nullptr, block, token);
          if (!row) return std::unexpected(row.error());
          if (kind(pos) == l_square) return failure(pos, unsupported_member_array_rank);
          if (kind(pos) != semi) return failure(pos, unsupported_member_declarator);
          field_type = bind_row_pointer(in, field_type, *row);
        } else if (anonymous) {
          token = pos - 1;  // The closing brace, not a fabricated identifier.
        } else if (!unnamed) {
          if (kind(pos) != identifier) return failure(pos, unsupported_member_declarator);
          ++pos;
        }
        const auto layout = placement ? placement : types.fixed_scalar_placement(field_type);
        if (!layout) return failure(token, unsupported_record_member);
        auto field = *layout;
        // N3096 §6.7.5. The strongest request applies to each declarator.
        // Preserve the natural type and publish the same overrides as C++.
        ast::u8 written = 0;
        ast::u8 stronger = 0;
        if (alignment) {
          if (kind(pos) == colon) return failure(alignment->token, invalid_alignment_declaration);
          if (!builtin || !ast::is_integral(*builtin) || ast::is_pointer(in, field_type) || kind(pos) == l_square)
            return failure(alignment->token, unsupported_record_member);
          written = ast::u8(alignment->bytes);
          if (written && written < field.align) return failure(alignment->token, alignment_below_natural);
          if (written > field.align) field.align = stronger = written;
        }
        const bool pointer_array = kind(pos) == l_square && ast::is_pointer(in, field_type);
        if (kind(pos) == colon) {
          if (after_comma && !bit_field_list) return failure(pos, unsupported_member_declarator);
          const auto colon_at = pos++;
          if (is_union && unnamed) return failure(colon_at, unsupported_union_bit_field);
          if (!native_layout) return failure(colon_at, unsupported_bit_field_target);
          if (kind(type_site) == identifier || !in.types.is<ast::TBuiltin>(field_type) ||
              (builtin != ast::Builtin::int_ && builtin != ast::Builtin::unsigned_int && builtin != ast::Builtin::bool_))
            return failure(colon_at, unsupported_bit_field_type);

          // N3096 §§6.6, 6.7.2.1/4–5. Use the same checked constant
          // evaluator and enumerator bindings as a member array bound.
          // A block may hide those bindings, so keep its literal subset.
          const auto start = pos;
          const auto end = initializer_end(tokens, start, semi);
          if (kind(end) == comma && !bit_field_list) return failure(end, unsupported_bit_field_width);
          if (end == start || end - start > ast::max_node_index / 8 ||
              (block && (end != start + 1 || kind(start) != int_lit)))
            return failure(start, unsupported_bit_field_width);
          auto scope = file_scope;
          scope.lookup_enumerator = LookupIntEnumerator{member_enumerator};
          const auto value = evaluate_scalar(std::nullopt, start, end, scope);
          if (!value) return failure(value.error().token, unsupported_bit_field_width);
          // Test the full constant before narrowing to the layout width.
          const auto bits = in.values.get<ast::VInt>(*value).bits;
          // N3096 §6.7.2.1/4. bool has one value bit even when its
          // addressable representation occupies an entire byte.
          if (bits.hi || bits.lo > ast::width_of(target, *builtin) || (!bits.lo && !unnamed))
            return failure(start, unnamed ? invalid_padding_width : invalid_bit_field_width);
          const auto width = ast::u8(bits.lo);
          pos = end;
          // N3096 §6.7.2/7. Only plain int follows the implementation
          // choice. AMD64 psABI Bit-Field Ranges specifies unsigned.
          // The pinned peers and AArch64 use signed plain int.
          if (*builtin == ast::Builtin::int_ && !explicit_signed && compatibility == ast::Compatibility::spec &&
              target.architecture == ast::Architecture::x86_64)
            field_type = ast::builtin(in, ast::Builtin::unsigned_int, ast::cv_of(field_type));
          // N3096 §§6.7.2.1/12, 6.7.10. Unnamed fields affect
          // placement but never consume a member or initializer ordinal.
          if (unnamed) {
            if (!first_padding) first_padding = colon_at;
            padding.push_back({u32(members.size()), field_type, width});
            placements.push_back(ast::unnamed_bit_field_placed(field, target, compatibility, width, 0));
            if (kind(pos) == comma && bit_field_list) {
              ++pos;
              continue;
            }
            if (kind(pos) != semi) return failure(pos, unsupported_member_declarator);
            ++pos;
            break;
          }
          field.bit_width = width;
        } else if (kind(pos) == l_square) {
          if (!allows_array || (after_comma && pointer_array)) return failure(pos, unsupported_member_declarator);
          // N3096 §§6.6, 6.7.2.1/3, 6.7.6.2. No variably modified
          // members. Check both bounds in source order and construct
          // the inner row first, just as for a file-scope array.
          const bool rows = !is_union && in.types.is<ast::TBuiltin>(in.canonical(field_type));
          if (kind(pos + 1) == r_square) {
            // N3096 §6.7.2.1/3,20. Keep the bound absent. Placement
            // reserves no elements but preserves the element alignment.
            // The offset can precede the end of the padded structure.
            if (is_union) return failure(pos, flexible_member_in_union);
            if (kind(pos + 2) != semi || kind(pos + 3) != r_brace)
              return failure(pos, unsupported_flexible_member);
            if (names.empty()) return failure(pos, flexible_member_without_prefix);
            flexible = true;
            field_type = types.array_unknown(field_type);
            field = ast::array_placed(field, 0, ast::ptrdiff_max_bytes(target));
            pos += 2;
          } else {
            const auto array = fixed_array(field_type, pos, ArraySite::member, rows, 0, &field, block, token);
            if (!array) return std::unexpected(array.error());
            field_type = *array;
            if (kind(pos) == l_square) return failure(pos, unsupported_member_array_rank);
          }
        }
        const bool more = kind(pos) == comma;
        if (kind(pos) != semi && !(more && ordinary_list && !pointer_array))
          return failure(pos, unsupported_member_declarator);
        // N3096 §6.7.2.1/15. Inject the names in declaration order,
        // leaving every physical field and its layout ordinal intact.
        const auto empty = in.names.intern("");
        const auto name = anonymous ? empty : name_at(token);
        const auto bind = [&](ast::NameId id, u32 at) -> std::expected<void, TranslationUnitError> {
          const auto [prior, fresh] = names.emplace(id, MemberBinding{u32(members.size()), at});
          if (!fresh) return failure(at, duplicate_member, ast::Loc{source_item, prior->second.token});
          return {};
        };
        if (anonymous) {
          // A named child contributes only its own name. Traverse
          // anonymous children in declaration order for prior sites.
          const auto promote = [&](this auto&& visit, const FileScopeRecord& child)
              -> std::expected<void, TranslationUnitError> {
            for (const auto& leaf : child.members) {
              const auto added = leaf.name == empty && leaf.inline_record
                  ? visit(child.inline_records[*leaf.inline_record]) : bind(leaf.name, leaf.name_token);
              if (!added) return added;
            }
            return {};
          };
          if (auto added = promote(children[*inline_record]); !added) return added;
        } else if (auto added = bind(name, token); !added) return added;
        members.push_back({{.name = name, .type = field_type, .bit_width = field.bit_width,
                            .explicit_alignment = stronger, .written_alignment = written},
                           token, after_comma ? std::nullopt : introduced_tag, inline_record});
        placements.push_back(field);
        ++pos;
        if (!more) break;
      }
    }
    if (members.empty() && first_padding) return failure(*first_padding, unsupported_unnamed_bit_field);
    if (members.empty()) return failure(pos, unsupported_record_member);
    ++pos;
    if (has_alias && kind(pos) != identifier) return failure(pos, expected_typedef_name);
    const auto alias_token = has_alias ? pos++ : keyword;
    auto name_token = tagged ? keyword + 1 : alias_token;
    // Keep the tag location for a named block definition. Its caller
    // consumes the optional declarators and semicolon.
    if (parent && !(block && tagged)) {
      // Leave the field qualifiers, declarator and semicolon to the caller.
      name_token = pos;
      while (kind(name_token) == kw_const || kind(name_token) == kw_volatile) ++name_token;
      if (!block && kind(pos) == semi) {
        // Distinct anonymous siblings have no declarator spelling.
        parent = ast::mix(*parent, u32(records.size()));
        name_token = pos - 1;
      } else if (kind(name_token) != identifier) return failure(name_token, unsupported_member_declarator);
    } else if (!parent && !object_base) {
      if (kind(pos) != semi) return failure(pos, has_alias ? unsupported_typedef_declarator : unsupported_record_use);
      ++pos;
    }
    auto scope = parent;
    if (object_base && !tagged) {
      if (kind(pos) != identifier) return failure(pos, unsupported_record_use);
      name_token = pos;
      const auto domain = ast::mix(ast::seed("ycxx.c23.unnamed_record_object"), owner);
      scope = ast::mix(domain, unnamed_object_ordinals[name_at(pos)]++);
    }
    const auto entity = binding ? binding->entity : record_entity(
        kind(name_token) == r_brace ? in.names.intern("") : name_at(name_token), false, is_union, scope);
    const auto type = types.class_type(entity);
    // A compatible repeated definition need not append another shape.
    // Hand back its actual type before the early exit below.
    if (object_base) *object_base = type;
    bool repeated = false;
    if (const auto prior = completed.find(entity); tagged && prior != completed.end()) {
      repeated = true;
      // C23 permits matching complete definitions in one scope (N3096
      // §§6.2.7/1, 6.7.2.3/1,4). Compare canonical types even when
      // one member spells a tag directly and the other uses a synonym.
      const auto& first = records[prior->second.index];
      // N3096 §§6.2.7/1, 6.7.2.3 example 1. At every depth a
      // named inline field has a distinct tagless type. Only Clang
      // accepts matching definitions of those fields (#4074, #5009).
      const auto matching_inline = [&](const RecordMember& a, const RecordMember& b) {
        return a.inline_record.has_value() == b.inline_record.has_value() &&
               (!a.inline_record || a.name == in.names.intern("") || compatibility == ast::Compatibility::clang);
      };
      const auto matches = [&](const RecordMember& a, const RecordMember& b) {
        if (!same_field(a, b)) {
          // Clang 23.1.6 keeps the first Pack definition even when a
          // later direct field names a differently sized structure (#4405).
          // This is a redeclaration exception only. Never make the tags
          // compatible or replace the first member type or its placement.
          if (compatibility != ast::Compatibility::clang || is_union || a.inline_record || b.inline_record ||
              a.name != b.name || a.bit_width != b.bit_width || a.written_alignment != b.written_alignment) return false;
          const auto left = in.canonical(a.type);
          const auto right = in.canonical(b.type);
          return ast::cv_of(left) == ast::cv_of(right) &&
                 named_record_kind(left) == kw_struct && named_record_kind(right) == kw_struct;
        }
        if (!matching_inline(a, b)) return false;
        if (!a.inline_record) return true;
        const auto& left = first.inline_records[*a.inline_record];
        const auto& right = children[*b.inline_record];
        const auto same_children = [&](this auto&& equal, const FileScopeRecord& x, const FileScopeRecord& y) -> bool {
          const auto member = [&](const RecordMember& l, const RecordMember& r) {
            return same_field(l, r) && matching_inline(l, r);
          };
          if (x.unnamed_bit_fields != y.unnamed_bit_fields || !std::ranges::equal(x.members, y.members, member))
            return false;
          return std::ranges::equal(x.inline_records, y.inline_records, equal);
        };
        return same_children(left, right);
      };
      if (first.unnamed_bit_fields != padding || !std::ranges::equal(first.members, members, matches))
        return failure(name_token, is_union ? incompatible_union_definition : incompatible_struct_definition,
                       ast::Loc{source_item, first.name_token});
    }
    auto alias = ast::EntityId::none;
    if (has_alias) {
      const auto bound = declare_alias(alias_token, type, !tagged);
      if (!bound) return std::unexpected(bound.error());
      alias = *bound;
    }
    // A completion or compatible redefinition refers to the same tag
    // as its first declaration, even if no additional shape is emitted.
    if (!parent && binding && binding->first != name_token)
      result.record_type_uses.emplace_back(name_token, binding->first);
    if (repeated) {
      if (alias != ast::EntityId::none)
        records.push_back({type, alias, keyword, name_token, {}, std::nullopt, alias_token, is_union});
      return {};
    }
    // N3096 §6.7.2.1/16–19, N3220 §6.7.3.2. Natural union layout
    // overlaps the fields and pads the largest to the record alignment.
    auto layout = ast::record_layout({}, placements, is_union, true, std::to_underlying(entity), nullptr, 0,
                                     ast::max_record_bytes(target, compatibility));
    if (layout.overflow) return failure(keyword, unsupported_record_layout);
    // N3096 §6.3.2.1/1. Summarize subobjects once at completion.
    // Arrays and by-value records propagate qualifications. Pointers
    // stop the walk, including self-referential links.
    StructureCopyLimits limits;
    limits.flexible = flexible;
    // N3096 §§6.5.2.2, 6.7.2.1, 6.9.1. Overlapping union arms
    // use the same ABI classifier as C++. A structure parameter
    // keeps its array subobject. Only an array parameter would decay.
    // Admit up to four fields per level or one fixed array of up
    // to eight ints or structures. Bound both bytes and depth. Overlapping
    // union arms can multiply the work of recursive classification
    // even when the object itself stays small (#4859).
    const auto integer = ast::builtin(in, ast::Builtin::int_);
    const auto parameter_field = [&](ast::QualType field) {
      // Named bit-fields travel in their containing record. The ABI
      // classifier uses their occupied bits, not a promoted argument.
      if (ast::cv_of(field) != ast::Cv::none) return false;
      // A pointer contributes its own representation only. Never
      // descend into a pointee, which may be incomplete or recursive.
      if (field == integer || field == ast::builtin(in, ast::Builtin::unsigned_int) ||
          ast::is_pointer(in, field)) return true;
      if (types.is_array(field)) {
        if (is_union || members.size() != 1) return false;
        const auto array = types.rec(field);
        if (!array.bound || array.bound > 8) return false;
        // A record's array subobject keeps its bound and element
        // qualification. Only a parameter itself would decay.
        field = in.canonical(array.inner);
        if (field == integer) return true;
        if (ast::cv_of(field) != ast::Cv::none) return false;
      }
      return types.is_class(field) && completed.at(types.class_of(field)).copy_limits.integer_parameter_shape;
    };
    limits.integer_parameter_shape = native_layout && tagged && !flexible && padding.empty() &&
                                     members.size() <= 4 && depth <= 3 && layout.placed.size <= 32;
    for (const auto& member : members) {
      const auto field = in.canonical(member.type);
      // AAPCS64 lowering cannot yet transport records with strengthened
      // alignment by value. Propagate that limit through nested records.
      if (!parameter_field(field) || (member.explicit_alignment && target.triple != ast::x86_64_linux.triple))
        limits.integer_parameter_shape = false;
      const auto element = types.innermost_array_element(field);
      if (!limits.const_member && (types.is_const(field) || types.is_const(element)))
        limits.const_member = member.name_token;
      if (!limits.volatile_member && (types.is_volatile(field) || types.is_volatile(element)))
        limits.volatile_member = member.name_token;
      if (types.is_class(element)) {
        const auto& child = completed.at(types.class_of(element)).copy_limits;
        if (!limits.const_member) limits.const_member = child.const_member;
        if (!limits.volatile_member) limits.volatile_member = child.volatile_member;
      }
    }
    // The immutable entity key uses the canonical type. A spelling-only
    // edit changes the revision's field type but must not retain a stale alias.
    for (auto& member : members)
      member.entity = register_entity({.kind = sema::EntityKind::data_member, .name = member.name,
          .type = in.canonical(member.type), .lang = ast::LangLinkage::c, .linkage = ast::Linkage::none, .scope = entity});
    std::optional<u32> declaration;
    if (!binding) declaration = keyword;
    else if (binding->first == name_token) declaration = name_token;
    records.push_back({type, alias, keyword, name_token, std::move(members), declaration, alias_token, is_union,
                       std::move(children), std::move(padding)});
    // Keep immediate physical ownership at every level. Entity IDs
    // and child indices survive moves of the enclosing vectors.
    for (const auto& child : records.back().inline_records)
      completed.at(types.class_of(child.type)).enclosing = entity;
    completed.emplace(entity, CompleteRecord{records.size() - 1, std::move(layout.placed), depth, is_union,
                                              limits, std::move(names), std::move(layout.offsets)});
    return {};
  };
  // Both nonnull and format use ordinary integer literal ordinals.
  const auto ordinal_type = [&](u32 token) -> std::optional<ast::Builtin> {
    if (kind(token) != int_lit) return std::nullopt;
    const auto& literal = region.literal(tokens[token]);
    if (literal.bad || literal.ud_suffix != lex::no_name) return std::nullopt;
    return sema::select_integer_literal_type(target, literal);
  };
  const auto read_gnu_format = [&](u32 attribute, u32& next, const DirectPrototype& prototype)
      -> std::expected<GnuFormat, TranslationUnitError> {
    if (kind(next) != l_paren) return failure(next, invalid_gnu_format_arguments);
    const auto selector_token = ++next;
    if (kind(selector_token) != identifier) return failure(selector_token, invalid_gnu_format_arguments);
    const auto selector = region.spelling(tokens[selector_token]);
    GnuFormatFamily family;
    if (selector == "printf" || selector == "__printf__") family = GnuFormatFamily::printf;
    else if (selector == "scanf" || selector == "__scanf__") family = GnuFormatFamily::scanf;
    else return failure(selector_token, unsupported_gnu_format_selector);
    if (kind(++next) != comma) return failure(next, invalid_gnu_format_arguments);
    const auto read_ordinal = [&](u32 token) -> std::optional<ast::u64> {
      if (!ordinal_type(token))
        return std::nullopt;
      return region.literal(tokens[token]).value;
    };
    const auto string_index_token = ++next;
    const auto string_index = read_ordinal(string_index_token);
    if (!string_index) return failure(string_index_token, invalid_gnu_format_arguments);
    if (kind(++next) != comma) return failure(next, invalid_gnu_format_arguments);
    const auto first_to_check_token = ++next;
    const auto first_to_check = read_ordinal(first_to_check_token);
    if (!first_to_check) return failure(first_to_check_token, invalid_gnu_format_arguments);
    if (kind(++next) != r_paren) return failure(next, invalid_gnu_format_arguments);
    ++next;

    // GNU ordinals name the adjusted fixed parameters and the variadic boundary.
    // The supported zero form describes a va_list declaration without changing its ABI.
    const auto& parameters = prototype.parameters;
    if (*string_index == 0 || *string_index > parameters.size())
      return failure(string_index_token, GnuFormatError{family, GnuFormatError::Reason::string_index});
    const auto format_type = parameters[*string_index - 1].object_type;
    if (!ast::is_pointer(in, format_type) || ast::builtin_of(in, ast::pointee_of(in, format_type)) != ast::Builtin::char_)
      return failure(string_index_token, GnuFormatError{family, GnuFormatError::Reason::string_type});
    const auto variadic = in.types.get<ast::TFunction>(prototype.function_type).variadic;
    if (*first_to_check != 0) {
      if (!variadic || *first_to_check != parameters.size() + 1)
        return failure(first_to_check_token, GnuFormatError{family, GnuFormatError::Reason::variadic_index});
    } else if (variadic || !parameters.back().written_va_list) {
      return failure(first_to_check_token, GnuFormatError{family, GnuFormatError::Reason::unsupported_va_list});
    }
    return GnuFormat{family, attribute, selector_token, string_index_token, first_to_check_token,
                     u32(*string_index), u32(*first_to_check)};
  };
  u32 pos = 0;

  // Prototype bounds are analyzed before the signature is validated.
  // Do not expose a function, record or enum through repeated indirection
  // (including an adjusted array parameter) to scalar expressions.
  const auto unsupported_leaf = [&](ast::QualType type) {
    while (ast::is_pointer(in, type)) type = ast::pointee_of(in, type);
    return ast::is_function(in, type) || types.is_class(type) || types.is_enum(type);
  };
  // N3096 §§6.2.3, 6.5.2.3. Resolve only a currently visible complete
  // record. Its member namespace already indexes the published
  // fields, including fields preceding the requested one in layout order.
  const auto visible_record = [&](ast::QualType record, bool allow_union = false, bool allow_inline = false)
      -> const CompleteRecord* {
    if (!types.is_class(record)) return nullptr;
    const auto found = completed.find(types.class_of(record));
    if (found == completed.end() || (!allow_union && found->second.union_)) return nullptr;
    // An inline definition is available only after its enclosing
    // definition publishes the path to the stored declaration.
    if (found->second.enclosing)
      return allow_inline && record_source(found->second).type == ast::without_cv(in.canonical(record)) ? &found->second : nullptr;
    const auto index = found->second.index;
    if (index >= result.records.size() || types.class_of(result.records[index].type) != found->first)
      return nullptr;
    return &found->second;
  };
  const auto complete_record = [&](ast::QualType record, bool allow_union) {
    // The enclosing definition must have published the inline type
    // before its members can participate in a whole-object copy.
    const auto* definition = visible_record(record, allow_union, true);
    return definition ? &definition->copy_limits : nullptr;
  };
  const auto member_in = [&](const FileScopeRecord& owner, const CompleteRecord& definition, ast::NameId name)
      -> std::expected<StructMember, IntExpressionProblem> {
    using enum IntExpressionProblem;
    // A name can cross several anonymous subobjects. Each field's
    // index and offset are relative to its immediate physical owner.
    const auto* source = &owner;
    const auto* layout = &definition;
    std::vector<StructMember::Enclosing> path;
    ast::u64 offset = 0;
    for (;;) {
      const auto index = layout->ordinals.find(name);
      if (index == layout->ordinals.end()) return std::unexpected(unknown_assignment_member);
      const auto ordinal = index->second.ordinal;
      const auto& field = source->members[ordinal];
      offset += layout->offsets[ordinal];
      if (field.name == name)
        return StructMember{field, ordinal, field.name_token, enum_integer(in.canonical(field.type)),
                            std::move(path), offset};
      if (!field.inline_record) return std::unexpected(unknown_assignment_member);
      path.push_back({field, ordinal});
      source = &source->inline_records[*field.inline_record];
      layout = &completed.at(types.class_of(source->type));
    }
  };
  const auto lookup_member = [&](ast::QualType record, ast::NameId name, bool allow_union)
      -> std::expected<StructMember, IntExpressionProblem> {
    using enum IntExpressionProblem;
    const auto* visible = visible_record(record, allow_union, true);
    if (!visible) return std::unexpected(unsupported_member_assignment_base);
    return member_in(record_source(*visible), *visible, name);
  };
  // N3096 §§6.2.1, 6.5.3.4. The nominal type survives a forward
  // declaration but only a visible definition supplies its padded size.
  const auto record_placement = [&](ast::QualType type, bool alignment, bool array)
      -> std::expected<ast::Placed, IntExpressionProblem> {
    const auto* definition = visible_record(type, true);
    if (!definition) return std::unexpected(alignment ? IntExpressionProblem::incomplete_alignof_type
                                                      : IntExpressionProblem::incomplete_sizeof_type);
    if (array && definition->copy_limits.flexible)
      return std::unexpected(alignment ? IntExpressionProblem::unsupported_alignof_operand
                                       : IntExpressionProblem::unsupported_sizeof_operand);
    return definition->placement;
  };
  // N3096 §§6.2.3, 6.5.3.4. Layout operators share the tag namespace.
  const auto layout_tag = [&](u32 token) -> std::optional<ast::QualType> {
    const auto tag = file_tags.find(name_at(token));
    if (tag == file_tags.end() || tag->second.key != kind(token - 1)) return std::nullopt;
    result.layout_references.emplace_back(token, tag->second.first);
    return types.class_type(tag->second.entity);
  };
  const auto layout_type = [&](u32 name, std::optional<ast::QualType> alias) {
    if (!alias) return layout_tag(name);
    const auto it = typedefs.find(name_at(name));
    if (it != typedefs.end() && it->second.type == *alias)
      result.layout_references.emplace_back(name, it->second.at.offset);
    return alias;
  };
  file_scope.lookup_tag = layout_tag;
  // N3096 §§6.2.3, 6.7.2.1, 7.21. Use the same target layout
  // as field accesses, including padding and union overlap.
  const auto member_offset = [&](u32 name, ast::QualType type, std::span<const OffsetStep> path)
      -> std::expected<ast::u64, IntExpressionError> {
    using enum IntExpressionProblem;
    const auto* definition = visible_record(in.canonical(type), true);
    if (!definition) return std::unexpected(IntExpressionError{name, invalid_offset_type});
    const auto* owner = &result.records[definition->index];
    ast::u64 offset = 0;
    // N3096 §7.21, DR 496. Every step is a contained subobject,
    // so the sum is bounded by the checked layout of the root.
    for (;;) {
      const auto member = path.front().at;
      path = path.subspan(1);
      const auto field = member_in(*owner, *definition, name_at(member));
      if (!field || field->field.bit_width)
        return std::unexpected(IntExpressionError{member, invalid_offset_member});
      result.layout_references.emplace_back(member, field->declaration_token);
      offset += field->offset;
      auto next = in.canonical(field->field.type);
      while (!path.empty() && path.front().index != ast::ConstId::none) {
        const auto step = path.front();
        path = path.subspan(1);
        const auto bad = std::unexpected(IntExpressionError{step.at, unsupported_offset_index});
        if (!types.is_array(next)) return bad;
        const auto& array = types.rec(next);
        const auto index = in.values.get<ast::VInt>(step.index).bits;
        if (index.hi || index.lo >= array.bound) return bad;
        next = in.canonical(array.inner);
        const auto element = types.innermost_array_element(next);
        const auto* record = visible_record(element, true);
        const auto stride = record ? types.fixed_placement(next, record->placement)
                                   : types.fixed_scalar_placement(next);
        if (!stride) return bad;
        offset += index.lo * stride->size;
      }
      if (path.empty()) return offset;
      definition = visible_record(next, true, true);
      if (!definition) return std::unexpected(IntExpressionError{path.front().at, invalid_offset_member});
      owner = &record_source(*definition);
    }
  };
  // N3096 §6.2.7/1. Distinct tags in one TU can be compatible
  // once both definitions are complete. Compare the declarations of
  // the two entities, even when one spelling is currently hidden.
  const auto compare_records = [&](ast::QualType from, ast::QualType to) {
    using enum RecordMatch;
    // N3096 §§6.2.7, 6.7.6.1. Follow direct structure links in
    // pairs. A back edge satisfies only that link, never the remaining
    // members. Keep the proof local to this use and its completions.
    using Pair = std::pair<ast::QualType, ast::QualType>;
    std::vector<Pair> pending{{ast::without_cv(in.canonical(from)), ast::without_cv(in.canonical(to))}};
    for (std::size_t next = 0; next < pending.size(); ++next) {
      const auto [source, destination] = pending[next];
      if (named_record_kind(source) != kw_struct || named_record_kind(destination) != kw_struct)
        return different;
      const auto* left = visible_record(source, false);
      const auto* right = visible_record(destination, false);
      if (!left || !right) return different;
      const auto& a = record_source(*left);
      const auto& b = record_source(*right);
      if (name_at(a.name_token) != name_at(b.name_token) || a.members.size() != b.members.size())
        return different;
      if (a.members.size() > 64 || !a.unnamed_bit_fields.empty() || !b.unnamed_bit_fields.empty())
        return unsupported;
      for (std::size_t i = 0; i < a.members.size(); ++i) {
        const auto& x = a.members[i];
        const auto& y = b.members[i];
        if (x.inline_record || y.inline_record || x.bit_width || y.bit_width) return unsupported;
        const auto tx = in.canonical(x.type);
        const auto ty = in.canonical(y.type);
        if (x.name != y.name || ast::is_pointer(in, tx) != ast::is_pointer(in, ty)) return different;
        if (!ast::is_pointer(in, tx)) {
          if (!admitted_integer_value(in, ast::without_cv(tx)) ||
              !admitted_integer_value(in, ast::without_cv(ty))) return unsupported;
          if (!same_field(x, y)) return different;
          continue;
        }
        const auto px = in.canonical(ast::pointee_of(in, tx));
        const auto py = in.canonical(ast::pointee_of(in, ty));
        if (named_record_kind(px) != kw_struct || named_record_kind(py) != kw_struct) return unsupported;
        if (same_field(x, y)) continue;
        if (x.written_alignment != y.written_alignment ||
            ast::cv_of(tx) != ast::cv_of(ty) || ast::cv_of(px) != ast::cv_of(py)) return different;
        const Pair link{ast::without_cv(px), ast::without_cv(py)};
        if (std::ranges::contains(pending, link)) continue;
        if (pending.size() == 64) return unsupported;
        pending.push_back(link);
      }
      if (left->placement.size != right->placement.size || left->placement.align != right->placement.align ||
          left->offsets != right->offsets) return unsupported;
    }
    return compatible;
  };
  const auto complete_struct_name = [&](ast::QualType type) -> std::optional<ast::NameId> {
    if (named_record_kind(type) != kw_struct) return std::nullopt;
    if (const auto* definition = visible_record(type, false))
      return name_at(record_source(*definition).name_token);
    return std::nullopt;
  };
  const auto note_designator = [&](u32 use, u32 declaration) {
    result.layout_references.emplace_back(use, declaration);
  };
  const LookupStructMember members{complete_record, compare_records, complete_struct_name, note_designator,
                                   lookup_member, record_placement,
                                   layout_type, member_offset};
  file_scope.lookup_member = members;
  // Only these targets have a distinct ABI record. On Darwin the
  // character pointer must not admit unrelated pointer typedefs.
  const auto prototype_va_list =
      target.va_list == ast::VaList::sysv_x86_64 || target.va_list == ast::VaList::aapcs64
          ? builtin_va_list : std::nullopt;
  const auto va_list_parameter = prototype_va_list.transform([&](ast::QualType type) {
    return in.canonical(ast::adjust_parameter(in, type));
  });
  const auto prototype_typedef = [&](u32 token) -> std::optional<ast::QualType> {
    if (prototype_va_list) {
      const auto found = typedefs.find(name_at(token));
      if (found != typedefs.end() && found->second.va_list_alias) return found->second.type;
    }
    // N3096 §§6.2.1, 6.7.8. The prototype reader has excluded names
    // hidden by earlier parameters. Keep the written alias before adjustment.
    const auto type = declared_typedef(token);
    if (type && (ast::is_function(in, *type) ||
                 (ast::is_pointer(in, *type) && ast::is_function(in, ast::pointee_of(in, *type)))))
      result.callback_parameter_typedefs.push_back({token, typedefs.at(name_at(token)).at.offset});
    return type;
  };
  const auto prototype_struct = [&](u32 token, lex::Tk key = kw_struct) -> std::optional<PrototypeStructBinding> {
    const auto tag = file_tags.find(name_at(token));
    if (tag == file_tags.end() || tag->second.key != key) return std::nullopt;
    return PrototypeStructBinding{types.class_type(tag->second.entity), tag->second.first};
  };
  const auto parse_prototype = [&](u32& cursor, ast::QualType return_type, ast::NameId owner_name,
                                   PrototypeForm form = PrototypeForm::ordinary)
      -> std::expected<DirectPrototype, TranslationUnitError> {
    const bool allow_grouped_callback = form != PrototypeForm::ordinary;
    // N3096 §§6.2.1/7, 6.7.6.2/1, 6.7.6.3/6. Only earlier parameters
    // hide outer names. Their adjusted types are available to sizeof.
    std::vector<ast::LocalRec> bound_locals;
    std::unordered_map<ast::NameId, std::optional<u32>> slots;
    const auto find_slot = [&](ast::NameId name) -> std::optional<u32> {
      const auto it = slots.find(name);
      if (it == slots.end()) return std::nullopt;
      return it->second;
    };
    const auto visible_typedef = [&](u32 token) -> std::optional<ast::QualType> {
      if (slots.contains(name_at(token))) return std::nullopt;
      return lookup_typedef(token);
    };
    const auto visible_object = [&](ast::NameId id) -> std::optional<ast::DeclRef> {
      if (slots.contains(id)) return std::nullopt;
      return lookup_object(id);
    };
    std::size_t introduced = 0;
    const auto hidden = [&](ast::NameId name) { return slots.contains(name); };
    const auto bound_enumerator = enumerator_lookup(&result.layout_references);
    const auto resolve_rows = [&](ast::QualType element, std::span<const ParameterArray> dimensions,
                                  std::span<const ParameterDeclaration> earlier, ParameterRowForm form)
        -> std::expected<ast::QualType, PrototypeError> {
      using enum PrototypeProblem;
      const auto reject = [](u32 token, PrototypeProblem problem) {
        return std::unexpected(PrototypeError{token, problem, {}});
      };
      // Array typedefs contribute their complete shape before the written
      // suffixes. Keep the rank bound shared with automatic arrays.
      if (form == ParameterRowForm::complete || dimensions.size() > 1 || types.is_array(element)) {
        if (!admitted_integer_object(in, types.innermost_array_element(element)))
          return reject(dimensions.front().open, unsupported_parameter_declarator);
        auto rank = dimensions.size();
        for (auto r = types.rec(element); r.kind == sema::TypeKind::array; r = types.rec(r.inner))
          if (!r.bound || ++rank > max_fixed_array_rank)
            return reject(dimensions.back().open, unsupported_parameter_declarator);
      }
      // N3096 §§6.7.2.1, 6.7.6.2/1, 6.7.6.3. Check even an
      // omitted bound before adjustment loses the array. A later
      // completion cannot supply this declaration's element type.
      std::optional<ast::Placed> record_layout;
      if (types.is_class(element)) {
        const auto* record = visible_record(element);
        const auto& outer = dimensions.front();
        if (!record || record->copy_limits.flexible)
          return reject(outer.open, invalid_array_element_type);
        if (outer.bound_parameter || kind(outer.bound_token) == star)
          return reject(outer.bound_token, unsupported_array_bound);
        record_layout = record->placement;
      }
      for (const auto& dimension : std::views::reverse(dimensions)) {
        const auto at = dimension.bound_token;
        const auto end = dimension.close;
        if (at == end || dimension.bound_parameter || kind(at) == star) continue;
        if (end - at > ast::max_node_index / 8) return reject(at, unsupported_array_bound);
        // Materialize the prototype scope only for bounds that need it.
        for (; introduced < earlier.size(); ++introduced) {
          const auto& parameter = earlier[introduced];
          if (!parameter.name) continue;
          const auto id = name_at(*parameter.name);
          // Keep the parameter in scope even when its type cannot
          // participate in an expression, including inside sizeof.
          if (unsupported_leaf(parameter.object_type)) {
            slots.emplace(id, std::nullopt);
            continue;
          }
          slots.emplace(id, static_cast<u32>(bound_locals.size()));
          bound_locals.push_back({id, parameter.object_type, ast::EntityId::none, ast::NodeId::none, 0});
        }
        auto scope = file_scope;
        scope.locals = bound_locals;
        scope.find_slot = find_slot;
        scope.lookup_typedef = visible_typedef;
        scope.lookup_object = visible_object;
        // N3096 §§6.2.1, 6.6, 6.7.6.2–3. A parameter hides an
        // enumerator even inside parentheses or a compound bound.
        scope.hidden = hidden;
        scope.lookup_enumerator = LookupIntEnumerator{bound_enumerator};
        if (at == dimensions.front().bound_token && form == ParameterRowForm::adjusted &&
            kind(at) == identifier && kind(at + 1) != l_paren && !lookup_enumerator(name_at(at)))
          return reject(at, unknown_array_bound_parameter);
        const auto bound = evaluate_scalar(std::nullopt, at, end, scope);
        if (!bound) return reject(at, unsupported_array_bound);
        const auto layout = record_layout ? record_layout : types.fixed_scalar_placement(element);
        if (!layout) return reject(at, unsupported_array_bound);
        const auto count = fixed_array_count(in, target, compatibility, *bound, layout->size);
        if (!count) return reject(at, count.error() == ArrayBoundProblem::nonpositive
                                         ? invalid_array_bound : array_bound_too_large);
        // Only an adjusted parameter loses its first dimension.
        if (form == ParameterRowForm::complete || dimension.open != dimensions.front().open)
          element = types.array(element, *count);
      }
      return element;
    };
    const auto nominal_typedef_site = [&](u32 token) -> std::optional<u32> {
      const auto alias = typedefs.find(name_at(token));
      if (alias == typedefs.end()) return std::nullopt;
      const auto type = alias->second.type;
      const auto base = record_pointer(in, type) ? ast::pointee_of(in, type) : type;
      // N3096 §§6.7.6.3 and 6.7.8. In direct declarations a named
      // union or enum alias and its tag designate the same parameter type.
      if (!direct_integer(type) && !struct_referent(base, allow_grouped_callback) &&
          !(allow_grouped_callback && named_record_kind(type) == kw_union))
        return std::nullopt;
      return alias->second.at.offset;
    };
    const auto parameter_tag = [&](u32 token) -> std::optional<PrototypeStructBinding> {
      // N3096 §§6.2.3, 6.7.2.3. Record the tag reference exactly as
      // for a result. An enum is neither a class nor a typedef use.
      if (kind(token - 1) == kw_enum) {
        const auto tag = visible_enum(token);
        if (!tag || !direct_integer(tag->type)) return std::nullopt;
        return PrototypeStructBinding{tag->type, result.enum_tag_uses.back().second};
      }
      return prototype_struct(token, kind(token - 1));
    };
    auto prototype = parse_direct_prototype(in, return_type, compatibility, tokens.subspan(cursor), cursor,
                                            LookupPrototypeTypedef{prototype_typedef}, ResolveParameterRows{resolve_rows},
                                            LookupPrototypeStruct{parameter_tag}, form,
                                            NominalTypedefSite{nominal_typedef_site}, prototype_va_list);
    if (!prototype) {
      if (const auto* error = std::get_if<PrototypeError>(&prototype.error())) {
        if (error->problem == PrototypeProblem::unknown_parameter_struct_tag ||
            error->problem == PrototypeProblem::unsupported_parameter_type) {
          // A failed struct lookup points at the identifier. Other
          // unsupported tag specifiers still point at their keyword.
          const auto keyword = error->problem == PrototypeProblem::unknown_parameter_struct_tag
              ? error->token - 1 : error->token;
          if (const auto prior = conflicting_tag(keyword)) return failure(keyword + 1, conflicting_tag_kind, prior);
        }
        if (error->problem == PrototypeProblem::array_bound_too_large)
          return failure(error->token, object_array_bound_too_large);
        const auto previous = error->prior_token.transform([&](u32 token) { return ast::Loc{source_item, token}; });
        return failure(error->token, *error, previous);
      }
      const auto& error = std::get<BuiltinSpecifierError>(prototype.error());
      return failure(error.token, error);
    }
    // N3096 §§6.2.1/4,7, 6.7.6.3/6. Preserve the written outer
    // suffix and binding omitted from the adjusted parameter type.
    for (const auto& parameter : prototype->parameters) {
      // A pointer typedef can hide a star. Check the adjusted type
      // independently of the spelling and keep arrays out of this
      // subset (N3096 §§6.7.6.3/6, 6.7.8/3).
      if (const auto pointee = enum_pointee(in, parameter.object_type)) {
        // #3883. Only a visibly completed nonfixed tagless enum under
        // one written star. Do not admit a pointer alias or array adjustment.
        const auto found = enum_integers.find(types.enum_of(*pointee));
        if (!parameter.enum_typedef || parameter.array || !allow_grouped_callback ||
            found == enum_integers.end() || !found->second.tagless)
          return failure(parameter.begin, PrototypeError{parameter.begin, PrototypeProblem::unsupported_parameter_type, {}});
      }
      if (record_double_pointer(in, parameter.object_type)) {
        const auto leaf = ast::pointee_of(in, ast::pointee_of(in, parameter.object_type));
        if (parameter.array || !allow_grouped_callback || !struct_referent(leaf, true))
          return failure(parameter.begin, PrototypeError{parameter.begin, PrototypeProblem::unsupported_parameter_type, {}});
      }
      if (const auto alias = parameter.record_typedef; alias && parameter.callback &&
          named_record_kind(typedefs.at(name_at(alias->use_token)).type) == kw_union) {
        // Match the explicit tag's restriction on grouped callback results.
        const auto token = parameter.callback->open;
        return failure(token, PrototypeError{token, PrototypeProblem::unsupported_parameter_declarator,
                       alias->declaration_token}, ast::Loc{source_item, alias->declaration_token});
      }
      if (const auto alias = parameter.record_typedef; alias && types.is_class(parameter.object_type) &&
          !named_record_kind(parameter.object_type)) {
        const auto token = parameter.name.value_or(parameter.end);
        return failure(token, PrototypeError{token, PrototypeProblem::unsupported_parameter_declarator,
                       alias->declaration_token}, ast::Loc{source_item, alias->declaration_token});
      }
      if (parameter.array) result.prototype_arrays.emplace_back(owner_name, *parameter.array);
      if (parameter.struct_tag) result.parameter_struct_tags.push_back(*parameter.struct_tag);
      if (parameter.record_typedef) result.record_parameter_typedefs.push_back(*parameter.record_typedef);
    }
    cursor = prototype->next_token;
    return std::move(*prototype);
  };

  // N3096 §§6.7.6.1, 6.7.6.3, 6.7.8. Members, objects and typedefs share
  // the adjusted prototype. Only a grouped star qualifies the pointer.
  const auto bind_function_type = [&](u32& cursor, ast::QualType ret, u32 name,
                                      const std::optional<GroupedFunctionPointer>& group,
                                      TranslationUnitProblem unsupported, bool allow_initializer = false)
      -> std::expected<ast::QualType, TranslationUnitError> {
    if (group && group->restricted) return failure(*group->restricted, restricted_function_pointer);
    cursor = group ? group->prototype_open : name + 1;
    const auto prototype = parse_prototype(cursor, ret, name_at(name));
    if (!prototype) return std::unexpected(prototype.error());
    if (!supported_callback_declaration(in, prototype->function_type) ||
        (!declarator_end(cursor) && !(allow_initializer && kind(cursor) == equal)))
      return failure(name, unsupported);
    // A pointer typedef can supply the entire parameter without
    // passing through the written-star checks above.
    for (const auto& parameter : prototype->parameters)
      if (record_pointer(in, parameter.object_type) &&
          named_record_kind(ast::pointee_of(in, parameter.object_type)) != kw_struct)
        return failure(name, unsupported);
    if (group) return ast::pointer_to(in, prototype->function_type, group->qualifiers);
    return prototype->function_type;
  };

  const auto is_gnu_attribute = [&](u32 token) {
    if (kind(token) != identifier) return false;
    const auto spelling = region.name(tokens[token]);
    return spelling == "__attribute__" || spelling == "__attribute";
  };

  const auto gnu_attribute_parens = [&](lex::Tk paren) {
    if (kind(pos) != paren) return false;
    ++pos;
    if (kind(pos) != paren) return false;
    ++pos;
    return true;
  };
  const auto open_gnu_attribute = [&] {
    ++pos;  // __attribute__ or __attribute
    return gnu_attribute_parens(l_paren);
  };
  const auto no_attribute_arguments = [&] {
    if (kind(pos) != l_paren) return true;
    ++pos;
    if (kind(pos) != r_paren) return false;
    ++pos;
    return true;
  };
  const auto is_always_inline = [](std::string_view spelling) {
    return spelling == "always_inline" || spelling == "__always_inline__";
  };
  struct AlwaysInlinePrefix {
    u32 introducer, token, width;
  };

  // N3096 §§6.2.1/7, 6.7.2.2. Both scopes check the initializer before
  // introducing each name. Only the enclosing declaration owns the bindings.
  const auto read_enumerators = [&](u32& pos, u32 limit, const FileScopeEnum* fixed, const IntCallContext& scope,
                                    const auto& previous, const auto& publish)
      -> std::expected<std::vector<PendingEnumerator>, TranslationUnitError> {
    std::vector<PendingEnumerator> pending;
    const auto int_type = types.builtin(ast::Builtin::int_);
    const auto constant_type = fixed ? fixed->type : int_type;
    const auto representation = fixed ? *fixed->record.underlying : int_type;
    const auto base = *ast::builtin_of(in, representation);
    const auto width = ast::width_of(target, base);
    const auto signed_base = ast::is_signed(target, base);
    // width_of counts one value bit for bool. Form the maximum in
    // the shared wide representation without shifting by a host width.
    const auto maximum = ast::wrap(ast::wide::bit_not({}), width - (signed_base ? 1u : 0u), false);
    for (;;) {
      if (kind(pos) != identifier) return failure(pos, expected_enumerator);
      const u32 token = pos++;
      const auto name = name_at(token);
      if (const auto prior = previous(name)) return failure(token, enumerator_name_conflict, prior);

      // N3096 §§6.3.1.3, 6.6, 6.7.2.2/3,9–15. Evaluate at the expression's
      // own width and signedness before testing representability in
      // the fixed base or, for ordinary enums in this subset, int.
      ast::Bits128 value{};
      auto initializer = ast::ConstId::none;
      u32 value_token = token;
      if (kind(pos) == equal) {
        value_token = ++pos;
        auto constant = evaluate_scalar(std::nullopt, value_token, limit, scope, &pos);
        if (!constant) {
          auto& error = constant.error();
          if (!error.detail.empty())
            return failure(error.token, EnumeratorEvaluationError{std::move(error.detail)});
          const auto* problem = std::get_if<IntExpressionProblem>(&error.problem);
          const bool missing = kind(error.token) == comma || kind(error.token) == r_brace;
          if (problem && (invalid_constant_operand(*problem) ||
                          *problem == IntExpressionProblem::unsupported_nested_call ||
                          (*problem == IntExpressionProblem::unsupported_token && missing)))
            return failure(error.token, invalid_enumerator_value);
          return failure(error.token, unsupported_enumerator_value);
        }
        initializer = *constant;
        value = ast::int_bits(in, initializer);
      } else if (!pending.empty()) {
        if (fixed && pending.back().value == maximum)
          return failure(token, fixed_enumerator_successor_overflow, ast::Loc{source_item, pending.back().token});
        value = ast::wide::add(pending.back().value, ast::Bits128{1, 0});
      }
      if (ast::wrap(value, width, signed_base) != value)
        return failure(value_token, fixed ? fixed_enumerator_out_of_range : enumerator_out_of_range);
      if (kind(pos) != comma && kind(pos) != r_brace) return failure(pos, unsupported_enumerator_value);
      // Its ordinary scope begins after this defining enumerator (both drafts §6.2.1/7).
      publish(name, FileScopeEnumeratorSource{
          token, ast::int_value(in, target, representation, value), constant_type, initializer});
      pending.push_back({name, token, value});
      if (kind(pos) == r_brace) break;
      ++pos;
      if (kind(pos) == r_brace) break;
    }
    ++pos;
    return pending;
  };

  // N3096 §§6.7, 6.7.6.3, 6.9.1. Each function declarator has its
  // own parameter scope. Only a sole declarator may introduce a body.
  const auto analyze_function = [&](ast::QualType return_type, ast::Storage storage, u32 name_token, u32 begin, bool first,
                                    const std::shared_ptr<const std::vector<u32>>& inline_sites,
                                    const std::optional<AlwaysInlinePrefix>& always_inline,
                                    const std::optional<PrototypeStructTagUse>& return_struct_tag,
                                    const std::optional<PrototypeTypedefUse>& return_record_typedef,
                                    const std::optional<PrototypeTypedefUse>& return_enum_typedef, PrototypeForm form)
      -> std::expected<void, TranslationUnitError> {
    const auto inline_tokens = inline_sites ? std::span<const u32>(*inline_sites) : std::span<const u32>{};
    const auto name = name_at(name_token);
    if (!inline_tokens.empty() && hosted && in.names.spelling(name) == "main")
      return failure(inline_tokens.front(), hosted_inline_main);
    const bool grouped_name = pos != name_token;
    ++pos;  // past the identifier or its closing parenthesis
    if (const auto prior = lookup_enumerator(name)) return failure(name_token, enumerator_name_conflict, prior);
    if (const auto* object = linked_object(name))
      return failure(name_token, object_name_conflict, ast::Loc{source_item, object->first_token});
    if (const auto alias = typedefs.find(name); alias != typedefs.end())
      return failure(name_token, ordinary_name_conflict, alias->second.at);

    auto prototype = parse_prototype(pos, return_type, name, form);
    if (!prototype) return std::unexpected(prototype.error());
    if (form == PrototypeForm::returning_callback)
      return_type = in.types.get<ast::TFunction>(prototype->function_type).ret;
    std::vector<GnuFormat> formats;
    std::optional<FunctionAsmLabel> asm_label;
    if (kind(pos) == kw_asm) {
      const u32 label_begin = pos++;
      if (kind(pos) != l_paren) return failure(pos, invalid_gnu_asm_label);
      ++pos;
      const auto after = ordinary_string_end(region, pos);
      if (!after) return failure(pos, invalid_gnu_asm_label_string);
      const auto& units = region.literal(tokens[pos]).units;
      if (units.empty() || std::ranges::contains(units, 0u)) return failure(pos, invalid_gnu_asm_label_string);
      pos = *after;
      if (kind(pos) != r_paren) return failure(pos, invalid_gnu_asm_label);
      ++pos;
      std::string spelling;
      spelling.reserve(units.size());
      for (u32 unit : units) spelling.push_back(static_cast<char>(unit));
      asm_label = FunctionAsmLabel{in.names.intern(spelling), {source_item, label_begin}, pos - label_begin};
    }
    const u32 attribute_begin = pos;
    std::vector<u32> nothrow_tokens, noreturn_tokens, malloc_tokens;
    std::vector<u32> nonnull_tokens;
    std::vector<u32> const_tokens, pure_tokens, warn_unused_result_tokens;
    std::optional<GnuPurityAttribute> gnu_purity;
    std::vector<ast::NodeId> attribute_nodes;
    ast::Builder builder(in, arena);
    // These GNU attributes are declaration facts separate from the C function type.
    const auto retain_attribute = [&](u32 token, u32 width, std::span<const ast::Child> arguments) {
      // Phase 7 promotes all three GNU const spellings to kw_const,
      // which has no identifier payload. Keep its actual token site.
      const auto attribute_name = in.names.intern(region.spelling(tokens[token]));
      const ast::Attribute node{in.names.intern("gnu"), attribute_name, builder.list(arguments)};
      attribute_nodes.push_back(builder.add(node, width));
    };
    while (is_gnu_attribute(pos)) {
      if (!open_gnu_attribute()) return failure(pos, invalid_gnu_function_attribute);
      while (kind(pos) != r_paren) {
        if (kind(pos) == comma) {
          ++pos;
          continue;
        }
        const bool gnu_const = kind(pos) == kw_const;
        if (kind(pos) != identifier && !gnu_const) return failure(pos, invalid_gnu_function_attribute);
        const u32 attribute = pos++;
        const auto spelling = region.spelling(tokens[attribute]);
        if (kind(pos) == coloncolon) return failure(pos, invalid_gnu_function_attribute);
        const bool gnu_format = spelling == "format" || spelling == "__format__";
        std::vector<ast::Child> arguments;
        if (spelling == "nothrow" || spelling == "__nothrow__") {
          nothrow_tokens.push_back(attribute);
          if (!no_attribute_arguments()) return failure(pos, gnu_nothrow_arguments);
        } else if (spelling == "noreturn" || spelling == "__noreturn__") {
          // Keep GNU spelling and location without inferring a control-flow
          // contract or applying C23 [[noreturn]] rules (N3096 §6.7.12.6).
          if (!no_attribute_arguments()) return failure(pos, gnu_noreturn_arguments);
          noreturn_tokens.push_back(attribute);
        } else if (spelling == "nonnull" || spelling == "__nonnull__") {
          if (kind(pos) != l_paren) return failure(attribute, unsupported_gnu_nonnull_arguments);
          ++pos;
          // The GNU ordinal is one-based within the adjusted fixed parameters.
          // This slice takes explicit integer literals and retains their types and source spans.
          for (;;) {
            // An empty list has the deferred all-pointer meaning. A
            // missing ordinal in a comma-separated list is malformed.
            if (kind(pos) == comma || kind(pos) == semi || kind(pos) == eof ||
                (kind(pos) == r_paren && !arguments.empty()))
              return failure(pos, invalid_gnu_function_attribute);
            const auto type = ordinal_type(pos);
            if (!type) return failure(pos, unsupported_gnu_nonnull_arguments);
            const u32 argument = pos++;
            const auto ordinal = region.literal(tokens[argument]).value;
            if (ordinal == 0 || ordinal > prototype->parameters.size())
              return failure(argument, gnu_nonnull_parameter_index);
            if (!ast::is_pointer(in, prototype->parameters[ordinal - 1].object_type))
              return failure(argument, gnu_nonnull_parameter_type);
            // Keep room for the enclosing attribute and the declaration's sequence.
            if (builder.draft_count() >= ast::max_node_index - 2)
              return failure(argument, unsupported_gnu_nonnull_arguments);
            const auto node = sema::integer_literal_node(in, target, *type, ordinal);
            arguments.push_back({builder.add(node, 1), argument - attribute});
            if (kind(pos) == r_paren) break;
            // Adjacent ordinals lack a separator. Operators can instead
            // continue a valid expression outside the literal subset.
            if (kind(pos) == int_lit || kind(pos) == semi || kind(pos) == eof)
              return failure(pos, invalid_gnu_function_attribute);
            if (kind(pos) != comma) return failure(pos, unsupported_gnu_nonnull_arguments);
            ++pos;
          }
          ++pos;
          nonnull_tokens.push_back(attribute);
        } else if (gnu_const || spelling == "pure" || spelling == "__pure__") {
          if (!no_attribute_arguments()) return failure(pos, gnu_const ? gnu_const_arguments : gnu_pure_arguments);
          if (ast::is_void(in, return_type))
            return failure(attribute, gnu_const ? unsupported_gnu_const_void_return : unsupported_gnu_pure_void_return);
          // GNU Common Attributes, const and pure. Neither implies the
          // C23 unsequenced type property (N3096 §6.7.12.7).
          const auto purity = gnu_const ? GnuPurityAttribute::Kind::const_ : GnuPurityAttribute::Kind::pure;
          if (gnu_purity && gnu_purity->kind != purity) {
            const auto prior = functions.lookup(name);
            const auto initial = prior && prior->first_gnu_purity ? *prior->first_gnu_purity : *gnu_purity;
            const auto at = initial.kind == purity ? gnu_purity->at : ast::Loc{source_item, attribute};
            const auto type = prototype->function_type;
            return failure(at.offset, FunctionDeclarationError{FunctionDeclarationProblem::conflicting_gnu_purity,
                {type, at}, PrototypeSite{type, initial.at}}, initial.at);
          }
          if (!gnu_purity) gnu_purity = GnuPurityAttribute{purity, {source_item, attribute}};
          (gnu_const ? const_tokens : pure_tokens).push_back(attribute);
        } else if (spelling == "malloc" || spelling == "__malloc__") {
          // GNU Common Attributes, malloc. Retain the written contract
          // without inferring aliasing facts or altering the function type.
          if (!no_attribute_arguments()) return failure(pos, unsupported_gnu_malloc_arguments);
          if (!ast::is_pointer(in, return_type)) return failure(attribute, unsupported_gnu_malloc_result);
          malloc_tokens.push_back(attribute);
        } else if (gnu_format) {
          const auto format = read_gnu_format(attribute, pos, *prototype);
          if (!format) return std::unexpected(format.error());
          formats.push_back(*format);
        } else if (spelling == "warn_unused_result" || spelling == "__warn_unused_result__") {
          // Preserve the GNU declaration attribute separately from C23
          // nodiscard (N3096 §6.7.12.2). Call diagnostics belong to #3421.
          if (!no_attribute_arguments()) return failure(pos, gnu_warn_unused_result_arguments);
          if (ast::is_void(in, return_type)) return failure(attribute, unsupported_gnu_warn_unused_result_void_return);
          warn_unused_result_tokens.push_back(attribute);
        } else if (is_always_inline(spelling)) {
          return failure(attribute, unsupported_gnu_always_inline_position);
        } else {
          return failure(attribute, unsupported_gnu_function_attribute);
        }
        if (builder.draft_count() >= ast::max_node_index - 1)
          return failure(attribute, unsupported_gnu_function_attribute);
        // Format metadata retains all three operand sites on the written prototype.
        if (!gnu_format) retain_attribute(attribute, pos - attribute, arguments);
        if (kind(pos) == comma) ++pos;
        else if (kind(pos) != r_paren) return failure(pos, invalid_gnu_function_attribute);
      }
      if (!gnu_attribute_parens(r_paren)) return failure(pos, invalid_gnu_function_attribute);
    }
    if (kind(pos) == kw_asm) return failure(pos, unsupported_gnu_asm_label_position);
    const auto canonical = in.canonical(prototype->function_type);
    const auto function = in.types.get<ast::TFunction>(canonical);
    // Check before a later tag definition can supply a layout.
    const auto admits_record = [&](ast::QualType type) {
      return admitted_record_parameter(in, function, type, complete_record(type, true));
    };
    const bool definition = kind(pos) == l_brace;
    if (always_inline && !definition)
      return failure(always_inline->introducer, unsupported_gnu_always_inline_position);
    if (definition) {
      if (grouped_name) return failure(name_token - 1, unsupported_declarator);
      if (types.is_class(return_type) && ast::cv_of(in.canonical(return_type)) != ast::Cv::none)
        return failure(name_token, unsupported_record_return_type);
      // Check the written pointer before signature adjustment. A
      // prederived typedef and an explicit star name the same result.
      if (record_pointer(in, return_type)) {
        const auto written = in.canonical(return_type);
        const auto leaf = in.canonical(ast::pointee_of(in, written));
        // N3096 §§6.7.6.1, 6.9.1. The result is a pointer object.
        // Its structure may be incomplete and a typedef need not intervene.
        if (!struct_referent(leaf, true) ||
            ast::cv_of(written) != ast::Cv::none || !sema::Sema::cv_within(ast::cv_of(leaf), ast::Cv::const_))
          return failure(name_token, FunctionDeclarationError{FunctionDeclarationProblem::unsupported_type,
                         {prototype->function_type, {source_item, name_token}}, {}});
      }
      for (const auto& parameter : prototype->parameters) {
        if (const auto alias = parameter.enum_typedef; alias && enum_pointee(in, parameter.object_type)) {
          const auto problem = PrototypeProblem::unsupported_enum_pointer_parameter_definition;
          return failure(alias->use_token, PrototypeError{alias->use_token, problem, alias->declaration_token},
                         ast::Loc{source_item, alias->declaration_token});
        }
        const auto& record = parameter.struct_tag ? parameter.struct_tag : parameter.record_typedef;
        if (record && parameter.array) {
          const auto open = parameter.array->open;
          return failure(open, PrototypeError{open, PrototypeProblem::unsupported_array_parameter_definition, {}});
        }
        if (record && types.is_class(parameter.object_type) && !admits_record(parameter.object_type)) {
          // N3096 §6.7.6.3/3. A later completion cannot repair the
          // definition. Keep this constraint separate from ABI limits.
          const auto problem = completed.contains(types.class_of(parameter.object_type))
              ? PrototypeProblem::unsupported_record_value_parameter_definition
              : PrototypeProblem::incomplete_record_value_parameter_definition;
          return failure(record->use_token, PrototypeError{record->use_token, problem, record->declaration_token},
                         ast::Loc{source_item, record->declaration_token});
        }
        if (parameter.written_va_list) {
          const auto token = parameter.begin;
          return failure(token, PrototypeError{token, PrototypeProblem::unsupported_va_list_parameter, {}});
        }
        // N3096 §§6.2.1, 6.7.6.3, 6.9.1. A named grouped
        // declarator already has the same pointer object and parameter
        // slot as a callback typedef. Its nested names stay local.
        if (parameter.callback && !parameter.name) {
          const auto token = parameter.callback->open;
          return failure(token, PrototypeError{token, PrototypeProblem::unsupported_callback_parameter_definition, {}});
        }
        if (parameter.restrict_tokens.empty()) continue;
        const auto token = parameter.restrict_tokens.front();
        return failure(token, PrototypeError{token, PrototypeProblem::unsupported_restrict_parameter_definition, {}});
      }
    }
    if (pos != attribute_begin) {
      const auto prior = functions.lookup(name);
      if (definition || ((!attribute_nodes.empty() || !formats.empty()) && prior && prior->definition))
        return failure(attribute_begin, unsupported_gnu_function_attribute_position);
    }
    if ((definition && !first) || kind(pos) == l_square) return failure(pos, unsupported_declarator);
    if (!definition && !declarator_end(pos)) return failure(pos, expected_declaration_end);

    std::optional<ast::Loc> nothrow;
    if (!nothrow_tokens.empty()) nothrow = ast::Loc{source_item, nothrow_tokens.front()};
    const auto group = functions.declare({name, {prototype->function_type, {source_item, name_token}},
                                          storage, definition, nothrow, gnu_purity, asm_label},
                                         LookupEnumInteger{direct_integer}, va_list_parameter, AdmitsRecordParameter{admits_record});
    if (!group) {
      const auto& error = group.error();
      const auto previous = error.previous.transform([](const PrototypeSite& site) { return site.at; });
      return failure(error.declaration.at.offset, error, previous);
    }

    // N3096 §§6.2.2/3–5, 6.7.4. A previous static declaration can
    // confer internal linkage on a plain or extern inline function.
    if (always_inline) {
      if (group->linkage != ast::Linkage::internal)
        return failure(always_inline->introducer, unsupported_gnu_always_inline_position);
      // #133: preserve the written GNU attribute without requesting
      // inlining. Definitions cannot have trailing attributes here.
      retain_attribute(always_inline->token, always_inline->width, {});
    }
    if (!inline_tokens.empty() && group->linkage != ast::Linkage::internal)
      return failure(inline_tokens.front(), unsupported_external_inline);

    std::vector<ast::ParamSema> params;
    params.reserve(prototype->parameters.size());
    for (const auto& param : prototype->parameters) {
      const auto spelling = param.name ? region.name(tokens[*param.name]) : std::string_view{};
      params.push_back({ast::EntityId::none, param.object_type, in.names.intern(spelling), ast::NodeId::none, 0});
    }
    // These bits are part of DeclSema's publication contract. Reuse the definitions
    // exported by ycxx.sema without invoking its C++ analysis.
    ast::u16 flags = sema::decl_flag::lang_c;
    if (definition) flags |= sema::decl_flag::definition;
    if (function.variadic) flags |= sema::decl_flag::variadic;
    const auto entity = function_entity(name, *group);
    if (const auto pending = block_declarations.find(name); pending != block_declarations.end()) {
      const auto& earlier = pending->second;
      const auto site = block_functions.lookup(name)->first;
      using P = FunctionDeclarationProblem;
      const auto conflict = [&](P problem) {
        return failure(name_token, FunctionDeclarationError{problem, {prototype->function_type, {source_item, name_token}},
                                                            site}, site.at);
      };
      if (group->linkage != earlier.linkage) return conflict(P::conflicting_linkage);
      if (entity != earlier.entity || !in.same_type(earlier.type, prototype->function_type))
        return conflict(P::incompatible_type);
      if (const auto used = block_uses.find(name); used != block_uses.end()) {
        if (asm_label && group->first.at.offset == name_token)
          return failure(asm_label->at.offset, FunctionDeclarationError{P::asm_label_after_use,
              {prototype->function_type, asm_label->at}, PrototypeSite{earlier.type, used->second}}, used->second);
        functions.note_use(name, used->second);
      }
    }
    auto attributes = in.intern_seq(std::span<const ast::NodeId>{});
    if (!attribute_nodes.empty())
      attributes = builder.commit(builder.seq(std::span<const ast::NodeId>(attribute_nodes)));
    const ast::DeclSema declaration{entity,
        prototype->function_type, ast::DeclKind::function, group->linkage, storage, ast::Access::none, flags,
        attributes, ast::NodeId::none, ast::ConstId::none, ast::NodeId::none,
        in.intern_seq(std::span<const ast::ParamSema>(params)),
        in.intern_seq(std::span<const ast::TemplateParamSema>{})};

    // The current function's name is visible in its body (N3096 and N3220 §6.2.1/7).
    const bool composed = group->first_distinct && group->first_enum_component &&
                          signed_integer_signature(in, group->visible.type, signature_integer);
    if (composed) {
      auto visible = declaration;
      visible.type = group->visible.type;
      composite_functions.insert_or_assign(name, visible);
    }
    auto lookup = [&](ast::NameId callee) -> const ast::DeclSema* {
      if (callee == name && !composed) return &declaration;
      return prior_function(callee);
    };
    std::optional<FunctionDefinition> body;
    if (definition) {
      const u32 end = body_end(tokens, pos);
      const bool hosted_main = hosted && group->linkage == ast::Linkage::external &&
                               in.names.spelling(name) == "main" && supported_main_signature(in, function, hosted);
      std::vector<std::pair<u32, u32>> static_locals;
      std::unordered_map<ast::NameId, u32> ordinals;
      const auto bind_static = [&](ast::NameId local, ast::QualType type, u32 index, u32 token) {
        // No linkage (§6.2.2/6). The TU owns the storage even for a
        // declaration in a shared header. Include type for resident edits.
        static_locals.emplace_back(index, token);
        const auto origin = ast::mix(owner, in.types.fp(type));
        auto record = sema::static_local_record(local, type, entity, ordinals[local]++, ast::LangLinkage::c, origin);
        return register_entity(std::move(record));
      };
      const auto positional_record = [&](ast::QualType type, const CompleteRecord& definition) {
        return LocalStructBinding{type, definition.placement.size, definition.placement.align,
                                  initializer_fields(definition),
                                  definition.copy_limits.flexible, definition.union_};
      };
      const auto nested_record = [&](ast::QualType type) -> std::optional<LocalStructBinding> {
        const auto* definition = visible_record(type, true, true);
        if (!definition || definition->copy_limits.flexible || definition->copy_limits.volatile_member) return std::nullopt;
        return positional_record(type, *definition);
      };
      const auto local_struct = [&](u32 token, std::optional<ast::QualType> alias, std::optional<u32> declaration)
          -> std::optional<LocalStructBinding> {
        // N3096 §6.7.8. Resolve the written name in its own namespace,
        // then look up the visible layout by the same nominal type.
        ast::QualType type;
        if (alias) {
          if (!declaration) {
            const auto binding = typedefs.find(name_at(token));
            if (binding == typedefs.end() || binding->second.type != *alias ||
                (!struct_referent(*alias, true) && named_record_kind(*alias) != kw_union))
              return std::nullopt;
            declaration = binding->second.at.offset;
          }
          result.local_record_typedefs.push_back({token, *declaration});
          type = in.canonical(*alias);
        } else {
          const auto tag = prototype_struct(token, kind(token - 1));
          if (!tag) return std::nullopt;
          if (token != tag->declaration_token)
            result.local_struct_tags.emplace_back(token, tag->declaration_token);
          type = tag->type;
        }
        const auto* definition = visible_record(type, true);
        if (!definition) return LocalStructBinding{.type = type, .size = 0, .align = 0,
                                                   .union_ = named_record_kind(type) == kw_union};
        return positional_record(type, *definition);
      };
      // N3096 §§6.2.1, 6.7.2.3. Each definition is distinct, even
      // for identical names and fields. Keep layout out of its identity.
      const auto scope = ast::mix(ast::mix(ast::seed("ycxx.c23.block_record"), owner), in.names.fp(name));
      u32 definitions = 0;
      std::optional<TranslationUnitError> record_error;
      // N3096 §§6.2.1, 6.2.3, 6.7.2.3. Overlay the current tag
      // namespace so type names, layout queries and declarators agree.
      // Only a new binding needs an undo entry. Entities and source
      // references remain valid when their names go out of scope.
      struct SavedTag {
        u32 token;
        ast::NameId name;
        std::optional<FileTag> prior;
      };
      std::vector<SavedTag> saved_tags;
      const auto install_tag = [&](u32 keyword) -> const FileTag& {
        const auto token = keyword + 1;
        const auto spelling = name_at(token);
        const auto prior = file_tags.find(spelling);
        const auto key = kind(keyword);
        saved_tags.push_back({token, spelling, prior == file_tags.end() ? std::nullopt : std::optional{prior->second}});
        const auto entity = record_entity(spelling, true, key == kw_union, ast::mix(scope, definitions++));
        named_records.emplace(entity, key);
        return file_tags.insert_or_assign(spelling, FileTag{entity, token, key}).first->second;
      };
      const auto declare_tag = [&](u32 keyword, u32 first) {
        const auto token = keyword + 1;
        const auto spelling = name_at(token);
        const auto key = kind(keyword);
        const auto prior = file_tags.find(spelling);
        // Only a standalone forward or definition hides an outer tag.
        const bool implicit = kind(token + 1) != semi && kind(token + 1) != l_brace;
        if (prior != file_tags.end() && (implicit || prior->second.first >= first)) {
          if (prior->second.key != key) {
            record_error = failure(token, conflicting_tag_kind, ast::Loc{source_item, prior->second.first}).error();
            return false;
          }
          // An implicit declaration records its use in local_struct.
          if (!implicit) result.local_struct_tags.emplace_back(token, prior->second.first);
          return true;
        }
        const auto& active = install_tag(keyword);
        if (kind(keyword + 2) != l_brace) publish_forward(keyword, active);
        return true;
      };
      const auto restore_tags = [&](u32 first) {
        while (!saved_tags.empty() && saved_tags.back().token >= first) {
          const auto& saved = saved_tags.back();
          if (saved.prior) file_tags.insert_or_assign(saved.name, *saved.prior);
          else file_tags.erase(saved.name);
          saved_tags.pop_back();
        }
      };
      // The member itself publishes the declaration anchor.
      const auto introduce_member_tag = [&](u32 keyword) { install_tag(keyword); };
      const auto define = [&](u32& cursor, const IntCallContext& context) -> std::optional<LocalStructBinding> {
        const auto keyword = cursor;
        if (const auto parsed = record_definition(cursor, keyword, result.records, ast::mix(scope, definitions++),
                                                  bind_function_type, &context, nullptr, 1, introduce_member_tag); !parsed) {
          record_error = parsed.error();
          return std::nullopt;
        }
        // A compatible repeated definition need not append a record.
        if (kind(keyword + 1) == identifier) {
          const auto type = types.class_type(file_tags.at(name_at(keyword + 1)).entity);
          // N3096 §6.7.2.1. Standalone definitions require no object
          // initialization or copy, even with a volatile or flexible field.
          if (kind(cursor) == semi) {
            if (const auto* record = visible_record(type, true)) return positional_record(type, *record);
            return std::nullopt;
          }
          return nested_record(type);
        }
        return nested_record(result.records.back().type);
      };
      const auto define_enumerators = [&](u32& cursor, const IntCallContext& context,
                                          LookupLocalTypes::PriorName prior, LookupLocalTypes::BindEnumerator bind) {
        if (!native_layout) {
          record_error = failure(cursor, unsupported_enum_target).error();
          return false;
        }
        const auto previous = [&](ast::NameId name) {
          return prior(name).transform([&](u32 token) { return ast::Loc{source_item, token}; });
        };
        const auto publish = [&](ast::NameId name, FileScopeEnumeratorSource entry) {
          bind(name, entry.token, {entry.value, entry.type});
        };
        cursor += 2;  // enum {
        auto parsed = read_enumerators(cursor, end, nullptr, context, previous, publish);
        if (!parsed) record_error = std::move(parsed.error());
        else if (kind(cursor) != semi) record_error = failure(cursor, unsupported_enum_declarator).error();
        else ++cursor;
        return !record_error;
      };
      const auto note_enumerator = [&](u32 use, u32 declaration) {
        result.body_enumerators.emplace_back(use, declaration);
      };
      const auto check_assertion = [&](u32& cursor, const IntCallContext& context) {
        const auto assertion = analyze_static_assertion(in, target, compatibility, source_item, region,
                                                        cursor, arena, context);
        if (!assertion) record_error = assertion.error();
        else if (assertion->second > end) record_error = failure(cursor, expected_assertion_close_paren).error();
        else {
          result.static_assertions.emplace_back(cursor, assertion->first);
          cursor = assertion->second;
        }
        return !record_error;
      };
      auto sema = analyze_int_return_body(in, target, *prototype, region, pos, end, arena, lookup,
                                          NoteFunctionUse{note_function_use}, LookupTypedef{lookup_typedef}, hosted_main,
                                          LookupIntObject{lookup_object},
                                          StaticLocalContext{bind_static, evaluate_scalar, compatibility,
                                                             remaining_table_bytes, source_item, warn, declare_extern,
                                                             StaticLocalContext::Definition{begin, name_token}, declare_function},
                                          members, LookupIntEnumerator{body_enumerator},
                                          va_list_parameter, LookupLocalTypes{local_struct, nested_record, visible_enum, define,
                                                                             note_designator, define_enumerators, note_enumerator,
                                                                             check_assertion, declare_tag, restore_tags, object_integer},
                                          LookupEnumInteger{signature_integer}, LookupEnumCall{enum_call});
      if (record_error) return std::unexpected(*record_error);
      if (!sema) {
        if (const auto* problem = std::get_if<IntReturnBodyProblem>(&sema.error().problem);
            problem && (*problem == IntReturnBodyProblem::unknown_local_union_tag ||
                        *problem == IntReturnBodyProblem::unknown_local_struct_tag ||
                        *problem == IntReturnBodyProblem::unknown_local_enum_tag)) {
          if (const auto prior = conflicting_tag(sema.error().token - 1))
            return failure(sema.error().token, conflicting_tag_kind, prior);
        }
        auto previous = sema.error().prior_token.transform([&](u32 token) { return ast::Loc{source_item, token}; });
        if (!previous && sema.error().callee_token) {
          if (const auto prior = functions.lookup(name_at(*sema.error().callee_token))) previous = prior->first.at;
        }
        return failure(sema.error().token, sema.error(), previous);
      }
      body = FunctionDefinition{*sema, pos, std::move(static_locals)};
      pos = end;
    } else {
      ++pos;
    }
    result.functions.push_back({name, declaration, *group, begin, pos, std::move(body), return_type, inline_sites,
                                std::move(nothrow_tokens), std::move(nonnull_tokens),
                                always_inline.transform([](const auto& prefix) { return prefix.token; }), return_struct_tag,
                                return_record_typedef, std::move(prototype->parameters),
                                std::move(const_tokens), std::move(pure_tokens), std::move(warn_unused_result_tokens),
                                std::move(noreturn_tokens), std::move(malloc_tokens), std::move(formats), asm_label,
                                return_enum_typedef});
    return {};
  };

  // A null structure pointer requires no layout of its referent.
  const auto static_scalar_field = [&](ast::QualType type) {
    return admitted_scalar_object(in, type) || (record_pointer(in, type) && !sema::Types::is_volatile(type));
  };

  // N3096 §6.7.10. The enclosing object already pays for the
  // complete target image. Bound the dense slots before allocating
  // them, including the fields visited for every record element.
  struct RecordRows {
    // A scalar element has no record fields. Each write then names a
    // single array index rather than a flattened row and field.
    const CompleteRecord* record;
    ast::u64 count;
    std::vector<ast::ConstId> zero;
    std::map<ast::u64, ast::ConstId> writes;
    // Only single record members may be unions here. The positional
    // slot stays zero independently of which variant occupies it.
    u32 union_member = 0;
    // When the first member is a structure its fields form one row.
    // The union around that row still has its own brace level and type.
    const CompleteRecord* enclosing_union = nullptr;
  };
  const auto prepare_aggregate_member = [&](ast::QualType type, u32 at, u32 declaration,
                                        std::map<std::size_t, RecordRows>& aggregates, std::size_t index,
                                        ast::u64 element_bytes = 0)
      -> std::expected<ast::ConstId, TranslationUnitError> {
    // A structure member is one row. It has no array level in the
    // source designator or in the final aggregate value.
    const bool array = types.is_array(type);
    const auto count = array ? types.rec(type).bound : 1;
    const auto element = array ? in.canonical(types.rec(type).inner) : type;
    if (array && !charge_static_array(in, target, remaining_table_bytes, type, element_bytes))
      return failure(at, static_record_budget_exceeded);
    if (array && admitted_scalar_object(in, element)) {
      aggregates.emplace(index, RecordRows{nullptr, count, {}, {}});
      return ast::ConstId::none;
    }
    const auto* found = visible_record(element, !array, !array);
    if (!found || found->copy_limits.flexible)
      return failure(at, unsupported_object_initializer, ast::Loc{source_item, declaration});
    const CompleteRecord* enclosing_union = nullptr;
    auto fields = initializer_fields(*found);
    if (found->union_) {
      if (fields.size() != 1 || fields.front().bit_width)
        return failure(at, unsupported_object_initializer, ast::Loc{source_item, declaration});
      const auto first = in.canonical(fields.front().type);
      if (types.is_class(first)) {
        // N3096 §6.7.10/18,21. The positional union slot belongs
        // to its first member. Reuse a single structure row for it.
        enclosing_union = found;
        found = visible_record(first, false, true);
        if (!found || found->copy_limits.flexible)
          return failure(at, unsupported_object_initializer, ast::Loc{source_item, declaration});
        if (!charge_dense_initializer(remaining_table_bytes, 1, 0))
          return failure(at, static_record_budget_exceeded);
        fields = initializer_fields(*found);
      } else if (!admitted_integer_object(in, first)) {
        return failure(at, unsupported_object_initializer, ast::Loc{source_item, declaration});
      }
    }
    if (!ast::array_size_fits(fields.size(), count, remaining_table_bytes) ||
        !charge_dense_initializer(remaining_table_bytes, fields.size() * count, 0))
      return failure(at, static_record_budget_exceeded);
    std::vector<ast::ConstId> values;
    values.reserve(fields.size());
    for (const auto& field : fields) {
      const auto leaf = in.canonical(field.type);
      // N3096 §6.7.10. A fixed scalar array in each row also
      // receives an empty initializer. Charge every visited element
      // before sharing a single typed zero across the outer rows.
      if (!field.bit_width && types.is_array(leaf) && admitted_scalar_object(in, in.canonical(types.rec(leaf).inner))) {
        if (!charge_static_array(in, target, remaining_table_bytes, leaf, 0, count))
          return failure(at, static_record_budget_exceeded);
        std::vector<ast::ConstId> empty;
        values.push_back(complete_static_array(in, target, leaf, empty));
        continue;
      }
      if (!static_scalar_field(leaf))
        return failure(at, unsupported_object_initializer, ast::Loc{source_item, field.name_token});
      values.push_back(static_scalar_zero(in, target, leaf));
    }
    if (values.empty()) return failure(at, unsupported_object_initializer, ast::Loc{source_item, declaration});
    aggregates.emplace(index, RecordRows{found, count, std::move(values), {}, 0, enclosing_union});
    return ast::ConstId::none;
  };

  // N3096 §§6.6, 6.7.10. A designator changes the current member.
  // Check even overridden clauses, then publish one shared aggregate
  // constant in declaration order. No runtime evaluation is reordered.
  const auto record_initializer = [&](ast::QualType type, u32& next, std::optional<u32> end = std::nullopt)
      -> std::expected<ast::ConstId, TranslationUnitError> {
    // N3096 §§6.7.6.2, 6.7.10/18–22. An array object starts
    // directly at the element cursor used by an array member.
    const bool root_array = types.is_array(type);
    const auto object = root_array ? in.canonical(types.rec(type).inner) : type;
    if (kind(next) != l_brace || !types.is_class(object) ||
        (root_array && (end || !types.rec(type).bound)))
      return failure(next, unsupported_object_initializer);
    const auto found = completed.find(types.class_of(object));
    if (found == completed.end()) return failure(next, unsupported_object_initializer);
    const auto& record = found->second;
    const auto members = initializer_fields(record);
    const auto ordinary_integer = [&](const sema::FieldRec& field) {
      return !field.bit_width && admitted_integer_object(in, in.canonical(field.type));
    };
    const auto supported_variant = [&](const sema::FieldRec& field) {
      const auto type = in.canonical(field.type);
      return ordinary_integer(field) || (types.is_class(type) && visible_record(type, false, true));
    };
    const bool starts_designated = record.union_ && kind(next + 1) == period;
    if (record.union_ && (members.size() != 1 || (!starts_designated && !supported_variant(members.front()))))
      return failure(next, unsupported_object_initializer);
    u32 union_member = 0;
    std::vector<ast::ConstId> values;
    std::map<std::size_t, RecordRows> aggregates;
    if (root_array) {
      if (record.union_ || record.copy_limits.flexible || members.empty() ||
          !std::ranges::all_of(members, ordinary_integer))
        return failure(next, unsupported_object_initializer);
      // A containing record prepays its members' storage. Here the
      // array itself owes the full padded extent of every element.
      if (record.placement.size > remaining_table_bytes) return failure(next, static_record_budget_exceeded);
      const auto prepared = prepare_aggregate_member(type, next, record_source(record).name_token,
                                                     aggregates, 0, record.placement.size);
      if (!prepared) return std::unexpected(prepared.error());
    } else {
      if (!charge_dense_initializer(remaining_table_bytes, members.size(), 0) ||
          record.placement.size > remaining_table_bytes)
        return failure(next, record.union_ ? static_union_budget_exceeded : static_record_budget_exceeded);
      remaining_table_bytes -= record.placement.size;
      // #4919. Only named file objects with flat structure storage admit
      // callback fields here. A bounded range belongs to a compound literal.
      const bool flat_structure = !end && !record.union_ && !record.copy_limits.flexible &&
          std::ranges::none_of(members, [&](const auto& member) {
            const auto field = in.canonical(member.type);
            return types.is_array(field) || types.is_class(field);
          });
      values.reserve(members.size());
      for (const auto& member : members) {
        if (starts_designated) {
          values.push_back(ast::ConstId::none);
          continue;
        }
        const auto field = in.canonical(member.type);
        if (types.is_array(field) || types.is_class(field)) {
          const auto zero = prepare_aggregate_member(field, next, member.name_token, aggregates, values.size());
          if (!zero) return std::unexpected(zero.error());
          values.push_back(*zero);
          continue;
        }
        if (!static_scalar_field(field) && !(flat_structure && callback_object(field) && !types.is_volatile(field)))
          return failure(next, unsupported_object_initializer, ast::Loc{source_item, member.name_token});
        values.push_back(static_scalar_zero(in, target, field));
      }
    }
    const auto slot_type = [&](std::size_t index) {
      if (root_array) return type;
      const auto& member = record.union_ ? record_source(record).members[union_member] : members[index];
      return in.canonical(member.type);
    };
    const auto leaf_value = [&](ast::QualType field, ast::ConstId array_zero)
        -> std::expected<ast::ConstId, TranslationUnitError> {
      const auto range = scalar_initializer_range(tokens, next);
      if (!range) return failure(range.error(), unsupported_object_initializer);
      if (range->next == next) return failure(next, unsupported_object_initializer);
      // Scalar arrays nested inside record rows still accept only {}.
      if (types.is_array(field) && !range->empty_braces()) return failure(next, unsupported_object_initializer);
      next = range->next;
      if (types.is_array(field)) return array_zero;
      return file_scalar(field, *range, false);
    };

    // N3096 §6.7.10/17–24, N3220 §6.7.11. Each brace pair has
    // its own current object. A designator resets to this level,
    // even after the last positional clause. Without braces continue
    // at the next leaf, climbing only as far as the enclosing list.
    enum class Level { member, element, field };
    struct Cursor {
      Level level;
      std::size_t member = 0;
      ast::u64 element = 0;
      std::size_t field = 0;
    };
    const auto select_member = [&](const CompleteRecord& owner, std::size_t& index, u32& variant)
        -> std::expected<void, TranslationUnitError> {
      if (kind(++next) != identifier) return failure(next, expected_initializer_member);
      const auto selected = owner.ordinals.find(name_at(next));
      if (selected == owner.ordinals.end())
        return failure(next, owner.union_ ? unknown_union_initializer_member : unknown_initializer_member);
      index = selected->second.ordinal;
      const auto& field = record_source(owner).members[index];
      // A promoted name is looked up twice. The enclosing slot
      // redirects the cursor, then the child consumes the spelling.
      if (field.name != name_at(next)) {
        if (&owner != &record || owner.union_ || !field.inline_record || index >= members.size())
          return failure(next, unsupported_object_initializer);
        --next;
        return {};
      }
      if (owner.union_) {
        if (&owner == &record) {
          // The native writer currently validates a non-first union
          // member as an integer. Keep other selections diagnosed here.
          if (!(index == 0 ? supported_variant(field) : ordinary_integer(field)))
            return failure(next, unsupported_object_initializer);
          // N3096 §6.7.10/18–21. A new variant replaces all writes
          // to the previous member. Repeated paths within one variant
          // instead keep siblings until a whole braced replacement.
          if (variant != index) aggregates.erase(0);
          const auto type = in.canonical(field.type);
          if (types.is_class(type) && !aggregates.contains(0)) {
            const auto zero = prepare_aggregate_member(type, next, field.name_token, aggregates, 0);
            if (!zero) return std::unexpected(zero.error());
          }
        } else if (!ordinary_integer(field)) {
          return failure(next, unsupported_object_initializer);
        }
        variant = u32(index);
        index = 0;
      }
      if (&owner == &record && index >= members.size()) return failure(next, excess_record_initializer_elements);
      if (end || root_array || record.union_ || owner.union_ || owner.enclosing)
        result.layout_references.emplace_back(next, field.name_token);
      ++next;
      return {};
    };
    const auto list = [&](this auto&& parse, Cursor start) -> std::expected<void, TranslationUnitError> {
      auto cursor = start;
      ++next;  // opening brace
      while (kind(next) != r_brace) {
        const bool designated = kind(next) == period || kind(next) == l_square;
        if (designated) {
          cursor = start;
          if (cursor.level == Level::member) {
            if (kind(next) != period) return failure(next, expected_initializer_member);
            const auto named = select_member(record, cursor.member, union_member);
            if (!named) return named;
          }
        }
        if (!root_array && cursor.member >= members.size())
          return failure(next, record.union_ ? excess_union_initializer_elements : excess_record_initializer_elements);
        const auto field = slot_type(cursor.member);
        const auto found_group = aggregates.find(cursor.member);
        auto* rows = found_group == aggregates.end() ? nullptr : &found_group->second;
        const bool single_record = rows && !rows->enclosing_union && types.is_class(field);
        if (designated) {
          bool needs_equal = true;
          if (rows && rows->enclosing_union && (cursor.level == Level::element ||
                                                (cursor.level == Level::member && kind(next) == period)))
            return failure(next, unsupported_object_initializer);
          if (single_record && cursor.level == Level::member && kind(next) == period)
            cursor.level = Level::field;
          if (cursor.level == Level::element || (cursor.level == Level::member && kind(next) == l_square)) {
            if (!rows || single_record || rows->enclosing_union) return failure(next, unsupported_object_initializer);
            if (kind(next) != l_square) return failure(next, expected_array_designator_index);
            const auto selected = file_designator(next, rows->count, rows->count, period);
            if (!selected) return std::unexpected(selected.error());
            cursor.element = selected->index;
            cursor.level = selected->chained ? Level::field : Level::element;
            needs_equal = selected->chained;
          }
          if (cursor.level == Level::field) {
            if (!rows->record) return failure(next, unsupported_object_initializer);
            if (kind(next) != period) return failure(next, expected_initializer_member);
            const auto named = select_member(*rows->record, cursor.field, rows->union_member);
            if (!named) return named;
          }
          if (needs_equal) {
            if (kind(next) != equal) return failure(next, expected_designator_equal);
            ++next;
          }
        }
        if (rows && cursor.level == Level::member && kind(next) == l_brace) {
          rows->writes.clear();
          rows->union_member = 0;
          const auto nested = parse({single_record ? Level::field : Level::element, cursor.member});
          if (!nested) return nested;
          ++cursor.member;
        } else if (rows) {
          if (cursor.level == Level::member) {
            // N3096 §6.7.10. A clause for the whole child starts
            // at its first field, even after a different variant
            // was selected by a previous designator.
            rows->union_member = 0;
            cursor.level = Level::element;
          }
          if (cursor.element >= rows->count) return failure(next, excess_array_initializer_elements);
          const auto width = rows->zero.size();
          const auto first = cursor.element * width;
          if (!rows->record) {
            const auto element = in.canonical(types.rec(field).inner);
            const auto value = leaf_value(element, ast::ConstId::none);
            if (!value) return std::unexpected(value.error());
            rows->writes[cursor.element++] = *value;
          } else if (cursor.level == Level::element && kind(next) == l_brace) {
            // Whole-row replacement drops omitted values and their
            // relocations. A single-field override keeps its siblings.
            rows->writes.erase(rows->writes.lower_bound(first), rows->writes.lower_bound(first + width));
            const auto nested = parse({Level::field, cursor.member, cursor.element});
            if (!nested) return nested;
            ++cursor.element;
          } else {
            cursor.level = Level::field;
            if (cursor.field >= width)
              return failure(next, rows->record->union_ ? excess_union_initializer_elements : excess_record_initializer_elements);
            const auto& leaf = record_source(*rows->record).members[rows->union_member + cursor.field];
            const auto value = leaf_value(in.canonical(leaf.type), rows->zero[cursor.field]);
            if (!value) return std::unexpected(value.error());
            rows->writes[first + cursor.field] = static_member_value(in, target, leaf, *value);
            if (++cursor.field == width && start.level != Level::field) {
              cursor.field = 0;
              ++cursor.element;
              cursor.level = Level::element;
            }
          }
          if (cursor.element == rows->count && start.level == Level::member)
            cursor = {Level::member, cursor.member + 1};
        } else {
          const auto& member = record.union_ ? record_source(record).members[union_member] : members[cursor.member];
          const auto value = leaf_value(field, values[cursor.member]);
          if (!value) return std::unexpected(value.error());
          values[cursor.member] = static_member_value(in, target, member, *value);
          ++cursor.member;
        }
        if (kind(next) == r_brace) break;
        if (kind(next) != comma) return failure(next, unsupported_object_initializer);
        ++next;
      }
      ++next;
      return {};
    };
    const auto parsed = list({root_array ? Level::element : Level::member});
    if (!parsed) return std::unexpected(parsed.error());
    if (end ? next != *end : !declarator_end(next)) return failure(next, unsupported_object_initializer);
    // Materialize the final rows once. Repeated brace resets visit only
    // explicit writes, never the entire unwritten tail of the array.
    for (const auto& [index, rows] : aggregates) {
      const auto field = slot_type(index);
      if (types.is_class(field)) {
        auto cells = rows.zero;
        for (const auto& [at, value] : rows.writes) cells[at] = value;
        sema::Values constants(in, types);
        if (rows.enclosing_union) {
          const auto& variant = record_source(*rows.enclosing_union).members[rows.union_member];
          const std::array active{constants.aggregate(variant.type, cells)};
          values[index] = constants.aggregate(field, active, rows.union_member);
        } else {
          values[index] = constants.aggregate(field, cells, rows.union_member);
        }
        continue;
      }
      const auto element = ast::without_cv(in.canonical(types.rec(field).inner));
      if (!rows.record) {
        std::vector<ast::ConstId> elements(rows.count, static_scalar_zero(in, target, element));
        for (const auto& [at, value] : rows.writes) elements[at] = value;
        values[index] = complete_static_array(in, target, field, elements);
        continue;
      }
      const auto zero = sema::Values(in, types).aggregate(element, rows.zero);
      std::vector<ast::ConstId> elements(rows.count, zero);
      const auto width = rows.zero.size();
      for (auto it = rows.writes.begin(); it != rows.writes.end();) {
        const auto row = it->first / width;
        auto cells = rows.zero;
        do {
          cells[it->first % width] = it->second;
          ++it;
        } while (it != rows.writes.end() && it->first / width == row);
        elements[row] = sema::Values(in, types).aggregate(element, cells);
      }
      const auto array = complete_static_array(in, target, field, elements);
      if (root_array) return array;
      values[index] = array;
    }
    return sema::Values(in, types).aggregate(type, values, union_member);
  };

  // N3096 §§6.2.4, 6.5.2.5, 6.6. Check the literal as an object
  // definition before converting its address to the destination type.
  // At file scope explicit static and omitted
  // storage specify the same duration for the unnamed object.
  const auto file_literal_type = [&](u32 open, u32 end) -> std::optional<u32> {
    if (end - open < 5 || kind(open) != l_paren) return std::nullopt;
    const bool explicit_static = kind(open + 1) == kw_static;
    const auto spec = open + 1 + explicit_static;
    const auto token = spec + (kind(spec) == kw_struct);
    if (!explicit_static && (kind(token + 1) != r_paren || kind(token + 2) != l_brace)) return std::nullopt;
    return token;
  };
  const auto file_literal = [&](ast::NameId name, u32 open, u32 token, u32 end)
      -> std::expected<FileScopeIntObject, TranslationUnitError> {
    if (kind(token) == kw_static) return failure(token, repeated_storage_class);
    const bool tagged = kind(token - 1) == kw_struct;
    auto brace = token + 2;
    if (brace >= end || kind(token + 1) != r_paren || kind(brace) != l_brace)
      return failure(token, unsupported_object_initializer);
    ast::QualType type;
    ast::ConstId initial;
    if (!tagged && kind(token) == kw_int) {
      const auto inner = scalar_initializer_range(tokens, brace);
      if (!inner) return failure(inner.error(), unsupported_object_initializer);
      if (inner->next != end) return failure(inner->next, unsupported_object_initializer);
      type = ast::builtin(in, ast::Builtin::int_);
      const auto value = file_scalar(type, *inner, false);
      if (!value) return std::unexpected(value.error());
      if (!charge_image(type)) return failure(open, unsupported_object_initializer);
      initial = *value;
    } else {
      if (kind(token) != identifier) return failure(token, unsupported_object_initializer);
      const auto record = tagged ? layout_tag(token) : lookup_typedef(token);
      if (!record || ast::cv_of(in.canonical(*record)) != ast::Cv::none || !types.is_class(*record))
        return failure(token, unsupported_record_use);
      type = in.canonical(*record);
      const auto* definition = visible_record(type);
      if (!definition || definition->copy_limits.flexible) return failure(token, unsupported_record_use);
      if (!tagged) layout_type(token, record);
      const auto value = record_initializer(type, brace, end);
      if (!value) return std::unexpected(value.error());
      initial = *value;
    }
    // One direct address per declarator. Value and source offset
    // edits must not change identity. Never enter ordinary lookup.
    const auto domain = ast::mix(ast::seed("ycxx.c23.file_literal"), owner);
    const auto key = ast::mix(ast::mix(domain, in.names.fp(name)), 0u);
    const auto id = register_entity({.kind = sema::EntityKind::variable, .name = in.names.intern(""),
        .type = type, .lang = ast::LangLinkage::c, .linkage = ast::Linkage::none,
        .head = ast::mix(key, in.types.fp(type))});
    const auto symbol = in.names.intern(std::format("__ycxx.compound.{}.0", in.names.spelling(name)));
    return FileScopeIntObject{symbol, id, ast::Linkage::none, type, open, std::nullopt,
                              FileScopeIntInitializer{open, initial}};
  };

  // The translation unit is a sequence of external declarations and definitions
  // (N3096 §6.9/1, N3220 §6.9.1/1).
  if (kind(pos) == eof) return failure(pos, empty_translation_unit);
  while (kind(pos) != eof) {
    // GNU Alternate Keywords, N3096 §6.9/1. The source item starts
    // at the first marker. Dispatch and relative offsets (including
    // static_assert) start at the underlying external declaration.
    const u32 written_begin = pos;
    skip_extension_markers(pos);
    if (kind(pos) == eof) return failure(pos - 1, missing_declaration_after_gnu_extension);
    const u32 begin = pos;
    const auto type_keyword = kind(pos) == kw_typedef ? pos + 1 : pos;
    if (const auto prior = conflicting_tag(type_keyword))
      return failure(type_keyword + 1, conflicting_tag_kind, prior);
    const auto key = kind(type_keyword);
    const bool record_keyed = key == kw_struct || key == kw_union;
    const bool tagged = record_keyed && kind(type_keyword + 1) == identifier;
    if (type_keyword == pos && tagged && kind(pos + 2) == semi) {
      publish_forward(pos, bind_tag(pos + 1));
      pos += 3;
      continue;
    }
    if (type_keyword != pos && file_record_definition(type_keyword)) {
      if (const auto record = record_definition(pos, type_keyword, result.records, std::nullopt, bind_function_type);
          !record)
        return std::unexpected(record.error());
      continue;
    }
    // N3096 §§6.7.2.2–3. Tag identity is independent of the
    // representation selected from the enumerator values in this revision.
    const bool named_enum = key == kw_enum && kind(type_keyword + 1) == identifier;
    const bool enum_typedef = key == kw_enum && type_keyword != pos;
    // N3096 §§6.7.2.3, 6.7.8. A leading typedef changes only
    // the trailing declarator, not the tag or its enumerators.
    const bool ordinary_definition = named_enum && kind(type_keyword + 2) == l_brace;
    const auto declare_enum_tag = [&](u32 token) {
      const auto tag = name_at(token);
      const auto identity = ast::mix(ast::mix(ast::seed("ycxx.c23.enum_tag"), owner), in.names.fp(tag));
      const auto entity = register_entity({.kind = sema::EntityKind::enum_, .name = tag,
          .lang = ast::LangLinkage::c, .linkage = ast::Linkage::none, .head = identity});
      file_tags.emplace(tag, FileTag{entity, token, kw_enum, result.enums.size()});
      return entity;
    };
    if (named_enum && kind(type_keyword + 2) == semi)
      return failure(type_keyword + 1, unsupported_enum_declarator);
    const FileScopeEnum* repeated = nullptr;
    if (ordinary_definition) {
      if (const auto prior = file_tags.find(name_at(type_keyword + 1)); prior != file_tags.end()) {
        repeated = &result.enums[*prior->second.enum_index];
        if (repeated->record.fixed)
          return failure(type_keyword + 1, incompatible_fixed_enum_base, ast::Loc{source_item, prior->second.first});
      }
    }
    FileScopeEnum* fixed = nullptr;
    if (named_enum && kind(type_keyword + 2) == colon) {
      const auto tag_token = type_keyword + 1;
      const auto tag = name_at(tag_token);
      pos = type_keyword + 3;
      const auto base = pos;
      BuiltinSpecifiers specifiers;
      while (specifiers.add(kind(pos), pos)) ++pos;
      const auto written = specifiers.resolve(in);
      if (!written) return failure(written.error().token, written.error());
      if (kind(pos) == kw_enum || kind(pos) == kw__BitInt) return failure(pos, invalid_fixed_enum_base);
      if (!*written) return failure(base, unsupported_fixed_enum_base);
      const auto builtin = ast::builtin_of(in, **written);
      if (!builtin || !ast::is_integral(*builtin)) return failure(base, invalid_fixed_enum_base);
      // N3096 §6.7.2.2/6,20. An explicit base without a body is
      // permitted only on a standalone tag declaration.
      if (kind(pos) != l_brace && (kind(pos) != semi || enum_typedef))
        return failure(pos, unsupported_fixed_enum_declarator);

      // N3096 §§6.7.2.2/5–7,15, 6.7.2.3/6. The first fixed declaration
      // completes the layout. A later definition fills the same enum.
      const auto underlying = types.builtin(*builtin);
      if (const auto earlier = file_tags.find(tag); earlier != file_tags.end()) {
        fixed = &result.enums[*earlier->second.enum_index];
        if (!fixed->record.fixed || fixed->record.underlying != underlying)
          return failure(tag_token, incompatible_fixed_enum_base, ast::Loc{source_item, earlier->second.first});
      } else {
        const auto entity = declare_enum_tag(tag_token);
        result.enums.push_back({.type = types.enum_type(entity), .enum_token = type_keyword,
                                .record = {.fixed = true, .underlying = underlying, .promotion = {}, .enumerators = {}},
                                .sources = {}, .tag_token = tag_token});
        fixed = &result.enums.back();
        // N3096 §6.7.2.2/15. Every fixed tag is complete, including
        // bases whose objects and direct signatures are not supported.
        enum_integers.emplace(entity, EnumInteger{underlying, false, true});
      }
      if (kind(pos) == semi) {
        ++pos;
        continue;
      }
      if (fixed->definition_token) repeated = fixed;
      else fixed->definition_token = tag_token;
      ++pos;
    }
    if (fixed || ordinary_definition || (key == kw_enum && kind(type_keyword + 1) == l_brace)) {
      const u32 enum_token = type_keyword;
      if (!native_layout) return failure(enum_token, unsupported_enum_target);
      if (!fixed) pos = enum_token + (ordinary_definition ? 3 : 2);
      // N3096 §§6.2.7/1, 6.7.2.3/1,4,7. Match by name, not position.
      // Parse a second list without publishing new entities or replacing
      // the first definition's source sites, even on a failed comparison.
      std::unordered_map<ast::NameId, std::optional<FileScopeEnumeratorSource>> members;
      if (repeated)
        for (const auto& entry : repeated->record.enumerators) members.emplace(entry.name, std::nullopt);
      const auto previous = [&](ast::NameId name) -> std::optional<ast::Loc> {
        if (const auto it = members.find(name); it != members.end()) {
          if (it->second) return ast::Loc{source_item, it->second->token};
          return std::nullopt;
        }
        return prior_ordinary(name);
      };
      bool matches = true;
      const auto publish = [&](ast::NameId name, FileScopeEnumeratorSource entry) {
        if (!repeated) {
          enumerator_names.emplace(name, entry);
          return;
        }
        auto [it, added] = members.try_emplace(name);
        it->second = entry;
        if (added || entry.value != enumerator_names.at(name).value) matches = false;
      };
      // N3096 §6.2.1/7. Before the defining enumerator ends, C = C
      // resolves the earlier C. Subsequent initializers see this list.
      const auto visible = [&](ast::NameId name, u32 use) -> std::optional<IntEnumerator> {
        if (const auto it = members.find(name); it != members.end() && it->second)
          return IntEnumerator{it->second->value, it->second->type};
        return initializer_enumerator(name, use);
      };
      auto scope = file_scope;
      scope.lookup_enumerator = LookupIntEnumerator{visible};
      auto parsed = read_enumerators(pos, u32(tokens.size() - 1), fixed, scope, previous, publish);
      if (!parsed) return std::unexpected(parsed.error());
      const auto& pending = *parsed;
      const auto int_type = types.builtin(ast::Builtin::int_);
      const auto constant_type = fixed ? fixed->type : int_type;
      std::optional<u32> alias_token;
      if (enum_typedef) {
        if (kind(pos) != identifier) return failure(pos, unsupported_enum_declarator);
        alias_token = pos++;
      }
      if (kind(pos) != semi)
        return failure(pos, unsupported_enum_declarator);
      ++pos;

      if (repeated) {
        if (!matches || pending.size() != repeated->record.enumerators.size())
          return failure(enum_token + 1, incompatible_enum_definition, ast::Loc{source_item, *repeated->definition_token});
        result.enum_tag_uses.emplace_back(enum_token + 1, *repeated->tag_token);
        if (alias_token) {
          const auto bound = declare_alias(*alias_token, repeated->type);
          if (!bound) return std::unexpected(bound.error());
        }
        continue;
      }
      if (!fixed) {
        const auto tag = ordinary_definition ? std::optional<u32>{enum_token + 1} : std::nullopt;
        const auto entity = [&] {
          if (tag) return declare_enum_tag(*tag);
          // The first enumerator identifies an unnamed enumeration
          // without incorporating its value.
          const auto scope = ast::mix(ast::seed("ycxx.c23.anonymous_enum"), owner);
          const auto identity = ast::mix(scope, in.names.fp(pending.front().name));
          return register_entity({.kind = sema::EntityKind::enum_, .name = in.names.intern(""),
              .lang = ast::LangLinkage::c, .linkage = ast::Linkage::none, .head = identity});
        }();
        const auto compatible = std::ranges::any_of(pending, [](const PendingEnumerator& member) {
          return ast::is_negative(member.value);
        }) ? int_type : ast::builtin(in, ast::Builtin::unsigned_int);
        result.enums.push_back({.type = types.enum_type(entity), .enum_token = enum_token,
                                .record = {.underlying = compatible, .promotion = compatible, .enumerators = {}},
                                .sources = {}, .tag_token = tag, .definition_token = tag});
        enum_integers.emplace(entity, EnumInteger{compatible, !tag});
      }
      auto& enumeration = fixed ? *fixed : result.enums.back();
      const auto entity = types.enum_of(enumeration.type);
      const auto compatible = *enumeration.record.underlying;
      enumeration.record.defined = true;
      enumeration.record.enumerators.reserve(pending.size());
      enumeration.sources.reserve(pending.size());
      for (const auto& member : pending) {
        const auto member_entity = register_entity({.kind = sema::EntityKind::enumerator, .name = member.name,
            .type = constant_type, .lang = ast::LangLinkage::c, .linkage = ast::Linkage::none, .scope = entity});
        enumeration.record.enumerators.push_back(
            {member.name, member_entity, ast::int_value(in, target, compatible, member.value)});
        enumeration.sources.push_back(enumerator_names.at(member.name));
      }
      // N3096 §§6.2.1/7, 6.7.2.3/9, 6.7.8/3. Only the completed
      // declarator introduces a synonym for this fresh nominal type.
      if (alias_token) {
        const auto bound = declare_alias(*alias_token, enumeration.type, !named_enum);
        if (!bound) return std::unexpected(bound.error());
      }
      continue;
    }
    if (kind(pos) == kw_static_assert) {
      auto scope = file_scope;
      scope.lookup_enumerator = LookupIntEnumerator{assertion_enumerator};
      scope.lookup = prior_function;
      // N3096 §§6.5.1.1, 6.7.2.2/15. An unevaluated controller
      // can use the compatible integer of a fixed enum at file scope,
      // just as it can in a function body.
      scope.lookup_enum_integer = signature_integer;
      const auto assertion = analyze_static_assertion(in, target, compatibility, source_item, region, begin, arena,
                                                      scope);
      if (!assertion) return std::unexpected(assertion.error());
      result.static_assertions.emplace_back(begin, assertion->first);
      pos = assertion->second;
      continue;
    }
    ast::Storage storage = ast::Storage::none;
    bool is_typedef = false;
    std::vector<u32> inline_tokens;
    std::optional<AlwaysInlinePrefix> always_inline;
    std::optional<FileScopeObjectAlignment> alignment;
    std::vector<FileScopeObjectAlignment> alignment_specifiers;
    const auto add_alignment = [&]() -> std::expected<void, TranslationUnitError> {
      const auto request = read_alignment(pos, LookupIntEnumerator{initializer_enumerator});
      if (!request) return std::unexpected(request.error());
      if (is_typedef) return failure(request->token, invalid_alignment_declaration);
      alignment_specifiers.push_back(*request);
      if (!alignment || request->bytes > alignment->bytes) alignment = *request;
      return {};
    };
    std::optional<u32> alias_specifier;
    BuiltinSpecifiers specifiers;
    for (;;) {
      const auto token = kind(pos);
      // Storage-class and type specifiers can be interleaved (N3096 §§6.7/1, 6.7.1/2,
      // N3220 §§6.7.1/1, 6.7.2/2).
      if (token == kw_alignas) {
        if (auto ok = add_alignment(); !ok) return std::unexpected(ok.error());
        continue;
      } else if (token == kw_extern || token == kw_static || token == kw_typedef) {
        if (is_typedef || storage != ast::Storage::none) return failure(pos, repeated_storage_class);
        if (token == kw_typedef) is_typedef = true;
        else storage = token == kw_extern ? ast::Storage::extern_ : ast::Storage::static_;
      } else if (token == kw_inline) {
        // N3096 §6.7.4/5 permits repetition.
        inline_tokens.push_back(pos);
      } else if (is_gnu_attribute(pos)) {
        const auto introducer = pos;
        if (!open_gnu_attribute()) return failure(pos, invalid_gnu_function_attribute);
        if (kind(pos) != identifier || !is_always_inline(region.name(tokens[pos])))
          return failure(introducer, unsupported_declaration_specifier);
        if (always_inline) return failure(introducer, unsupported_gnu_always_inline_position);
        const auto attribute = pos++;
        if (!no_attribute_arguments()) return failure(pos, gnu_always_inline_arguments);
        always_inline = AlwaysInlinePrefix{introducer, attribute, pos - attribute};
        if (kind(pos) == comma) return failure(pos, unsupported_gnu_always_inline_position);
        if (!gnu_attribute_parens(r_paren)) return failure(pos, invalid_gnu_function_attribute);
        continue;
      } else if (const auto prior = conflicting_tag(pos)) {
        return failure(pos + 1, conflicting_tag_kind, prior);
      } else if (!is_typedef && file_record_definition(pos)) {
        break;
      } else if ((token == kw_struct || (token == kw_union &&
                  (is_typedef || kind(pos + 2) == kw_const || (kind(pos + 2) == identifier &&
                   (kind(pos + 3) == l_paren || kind(pos + 3) == equal || declarator_end(pos + 3))))) ||
                  token == kw_enum) && kind(pos + 1) == identifier) {
        break;
      } else if (token == kw_register) {
        if (alignment) return failure(alignment->token, invalid_alignment_declaration);
        // File-scope register remains unsupported. Locate a forbidden
        // alignment specifier even when builtin type specifiers intervene.
        BuiltinSpecifiers intervening;
        u32 next = pos + 1;
        while (intervening.add(kind(next), next, LookupTypedef{file_typedef})) ++next;
        if (kind(next) == kw_alignas) return failure(next, invalid_alignment_declaration);
        return failure(pos, unsupported_declaration_specifier);
      } else if (token == kw_constexpr || token == kw_auto || token == kw_thread_local ||
                 token == kw_struct || token == kw_union || token == kw_enum || token == kw_static_assert) {
        return failure(pos, unsupported_declaration_specifier);
      } else if (!specifiers.add(token, pos, LookupTypedef{file_typedef})) {
        break;
      } else if (token == identifier) {
        alias_specifier = pos;
      }
      ++pos;
    }
    if (alignment && is_typedef) return failure(alignment->token, invalid_alignment_declaration);
    if (alignment && kind(pos) == kw_union)
      return failure(alignment->token, unsupported_aligned_object);
    if (always_inline && (is_typedef || inline_tokens.empty()))
      return failure(always_inline->introducer, unsupported_gnu_always_inline_position);
    auto type = specifiers.resolve(in);
    if (!type) return failure(type.error().token, type.error());
    // N3096 §§6.2.1, 6.2.3, 6.7.2.3, 6.7.6.1, 6.7.8. A typedef
    // can introduce a tag. Prototype results use the same visible tag
    // lookup as parameters, independent of ordinary names and layout.
    const bool tag_specifier = kind(pos) == kw_struct || kind(pos) == kw_union;
    // N3096 §§6.2.2/4, 6.7, 6.9.2. A bare extern declaration
    // needs no layout. Its eventual initializer requires a complete
    // type at the definition, even when that definition says extern.
    const auto record_object_name = [&](u32 token, ast::QualType type) {
      if (kind(token) != identifier) return false;
      if (kind(token + 1) == equal || kind(token + 1) == l_square) return true;
      if (!declarator_end(token + 1)) return false;
      if (storage == ast::Storage::extern_) return true;
      // N3096 §§6.7.3, 6.9.2. Qualification affects access, not
      // completeness or zero initialization. Keep the qualified type
      // on the declaration for redeclarations and member designators.
      return visible_record(type, true) != nullptr;
    };
    // N3096 §§6.7.2.3, 6.7.6.1. Recognize the same object
    // declarator after a definition, a first tag use or a typedef.
    const auto pointer_object = [&](u32 at) {
      return kind(at) == star && kind(at + 1) == identifier && declarator_end(at + 2);
    };
    std::optional<PrototypeStructTagUse> return_struct_tag;
    const bool enum_tag = kind(pos) == kw_enum;
    // N3096 §§6.7, 6.7.2.1, 6.7.2.3. A record definition supplies
    // a declaration specifier. Its declarators share the ordinary
    // object path and see the completed layout from this point on.
    const bool defines_record = !is_typedef && file_record_definition(pos);
    if (defines_record) {
      if (*type) return failure(pos, BuiltinSpecifierError{pos, BuiltinSpecifierProblem::incompatible});
      const auto keyword = pos;
      ast::QualType base{};
      if (const auto parsed = record_definition(pos, keyword, result.records, std::nullopt, bind_function_type,
                                                nullptr, &base); !parsed)
        return std::unexpected(parsed.error());
      if (kind(pos) == semi) {
        if (keyword != begin) return failure(keyword, unsupported_record_use);
        ++pos;
        continue;
      }
      if (!record_object_name(pos, base) && !(kind(keyword) == kw_struct && pointer_object(pos)))
        return failure(pos, unsupported_record_use);
      *type = in.qualified(base, specifiers.qualifiers());
    } else if (enum_tag) {
      // N3096 §§6.2.3, 6.7.2.3, 6.7.6.3. A result or typedef tag uses the
      // tag namespace. As for a field, retain the reference separately
      // from the ordinary typedef namespace and the canonical type.
      if (*type) return failure(pos, BuiltinSpecifierError{pos, BuiltinSpecifierProblem::incompatible});
      const auto token = pos + 1;
      const auto result_type = visible_enum(token);
      // N3096 §§6.7.2.2/15, 6.7.8. A visible fixed tag is complete
      // even when its representation is outside the direct call subset.
      if (!result_type || (!is_typedef && !direct_integer(result_type->type)))
        return failure(token, unsupported_enum_declarator);
      pos += 2;
      if (specifiers.qualifiers() != ast::Cv::none || kind(pos) == kw_const || kind(pos) == kw_volatile)
        return failure(token, unsupported_qualified_enum_result, ast::Loc{source_item, result.enum_tag_uses.back().second});
      *type = result_type->type;
    } else if (tag_specifier) {
      if (*type) return failure(pos, BuiltinSpecifierError{pos, BuiltinSpecifierProblem::incompatible});
      const auto keyword = pos++;
      const auto token = pos++;
      while (kind(pos) == kw_const || kind(pos) == kw_volatile || kind(pos) == kw_alignas) {
        if (kind(pos) == kw_alignas) {
          if (auto ok = add_alignment(); !ok) return std::unexpected(ok.error());
        } else {
          specifiers.add(kind(pos), pos);
          ++pos;
        }
      }
      if (is_typedef) {
        // N3096 §§6.7.3, 6.7.8. Keep const on the named structure
        // itself, below any pointer derived later from the synonym.
        const bool bare = kind(pos) == identifier &&
            (specifiers.qualifiers() == ast::Cv::none ||
             (kind(keyword) == kw_struct && specifiers.qualifiers() == ast::Cv::const_));
        // A grouped pointer names the function, not an object of
        // its result type. Defer completeness to the invocation.
        const bool factory = kind(keyword) == kw_struct && specifiers.qualifiers() == ast::Cv::none &&
                             grouped_function_pointer(tokens, pos).has_value();
        if (!bare && !factory && (kind(keyword) == kw_union || kind(pos) != star))
          return failure(pos, unsupported_typedef_declarator);
        const auto& tag = bind_tag(token);
        const auto base = types.class_type(tag.entity);
        if (tag.first == token)
          result.records.push_back({base, ast::EntityId::none, keyword, token, {}, token, 0, tag.key == kw_union});
        if (factory && tag.first != token) result.result_struct_tags.push_back({token, tag.first});
        *type = in.qualified(base, specifiers.qualifiers());
      } else {
        // N3096 §6.7.2.3. An extern record or a pointer object
        // can introduce its own incomplete tag at file scope.
        if ((storage == ast::Storage::extern_ && kind(pos) == identifier && declarator_end(pos + 1)) ||
            (kind(keyword) == kw_struct && pointer_object(pos)))
          publish_forward(keyword, bind_tag(token));
        const auto tag = prototype_struct(token, kind(keyword));
        if (kind(pos) != star && !(tag && record_object_name(pos, tag->type)) &&
            !(kind(pos) == identifier && kind(pos + 1) == l_paren && tag))
          return failure(pos, unsupported_record_return_type);
        if (!tag) return failure(token, kind(pos) == star ? unknown_return_struct_tag : unsupported_record_use);
        *type = in.qualified(tag->type, specifiers.qualifiers());
        if (tag->declaration_token != token)
          return_struct_tag = PrototypeStructTagUse{token, tag->declaration_token};
      }
    }
    if (!*type) return failure(pos, missing_type_specifier);
    // N3096 §§6.7/3, 6.7.8/3. Keep the ABI type before any array
    // adjustment. Only an implicit builtin lacks a prior typedef here.
    if (alias_specifier) {
      const auto binding = typedefs.find(name_at(*alias_specifier));
      if (binding == typedefs.end() || binding->second.va_list_alias) {
        if (!is_typedef || specifiers.qualifiers() != ast::Cv::none)
          return failure(*alias_specifier, unsupported_builtin_va_list_use);
        if (!inline_tokens.empty()) return failure(inline_tokens.front(), inline_requires_function);
        if (kind(pos) != identifier) return failure(pos, unsupported_builtin_va_list_use);
        if (kind(pos + 1) != semi) return failure(pos + 1, unsupported_builtin_va_list_use);
        const auto bound = declare_alias(pos, **type, false, true);
        if (!bound) return std::unexpected(bound.error());
        pos += 2;
        continue;
      }
    }
    // N3096 §§6.7.3, 6.7.8. A complete array synonym supplies the
    // element qualifiers and bound. Further derivations are separate.
    const bool array_alias = ast::is_array(in, **type);
    const bool record_alias = types.is_class(**type);
    const bool enum_alias = types.is_enum(**type);
    const bool function_alias = ast::is_function(in, **type);
    if (function_alias && !is_typedef) return failure(pos, unsupported_declarator);
    if (function_alias && specifiers.qualifiers() != ast::Cv::none)
      return failure(begin, unsupported_typedef_declarator);
    std::optional<PrototypeTypedefUse> return_enum_typedef;
    if (enum_alias && !is_typedef && !enum_tag) {
      if (!alias_specifier || !direct_integer(**type)) return failure(pos, unsupported_enum_declarator);
      const auto& alias = typedefs.at(name_at(*alias_specifier));
      return_enum_typedef = PrototypeTypedefUse{*alias_specifier, alias.at.offset};
    }
    const auto record_kind = named_record_kind(**type);
    // N3096 §§6.2.3/1, 6.7.8/3. Preserve the ordinary alias spelling
    // separately from the nominal result or pointee type.
    std::optional<PrototypeTypedefUse> return_record_typedef;
    if ((record_alias || record_pointer(in, **type)) && !is_typedef && !tag_specifier) {
      if (!alias_specifier) return failure(begin, unsupported_record_use);
      const auto& alias = typedefs.at(name_at(*alias_specifier));
      return_record_typedef = PrototypeTypedefUse{*alias_specifier, alias.at.offset};
    }
    if (is_typedef && !inline_tokens.empty()) return failure(inline_tokens.front(), inline_requires_function);
    // N3096 §6.7.6/1,6. Only a single pair around the identifier
    // is transparent here. A grouped star changes the derivation.
    const auto grouped_function_name = [&](u32 at) {
      return kind(at) == l_paren && kind(at + 1) == identifier &&
             kind(at + 2) == r_paren && kind(at + 3) == l_paren;
    };
    // N3096 §§6.7.6.1–2, 6.7.8. An object and its typedef use the
    // same declarator. Bind grouped stars around the checked row before
    // deciding whether the declared name itself denotes an array.
    const auto file_name = [&](ast::QualType& declared, TranslationUnitProblem missing)
        -> std::expected<u32, TranslationUnitError> {
      const auto unsupported = is_typedef ? unsupported_typedef_declarator : unsupported_declarator;
      const auto start = pos;
      if (!pointer_declarator(in, declared, tokens, pos, RowPointers::bind) || kind(pos) == l_square)
        return failure(pos, unsupported);
      if (!is_typedef && grouped_function_name(pos)) {
        pos += 2;  // Leave pos on the last token, but return the identifier site.
        return pos - 1;
      }
      // N3096 §§6.7.6.1, 6.7.6.3, 6.7.8/3. Form one adjusted C
      // function type for typedefs and objects. Only a grouped star wraps
      // that type in a pointer. Leave (*p) and (*p)[n] to object_name.
      {
        const auto group = grouped_function_pointer(tokens, pos, !is_typedef);
        const bool direct = is_typedef && kind(pos) == identifier && kind(pos + 1) == l_paren &&
                            !record_alias && !enum_alias && !record_pointer(in, declared);
        if (direct || (group && group->name)) {
          const auto name = direct ? pos : *group->name;
          const auto bound = bind_function_type(pos, declared, name, group, unsupported, !is_typedef);
          if (!bound) return std::unexpected(bound.error());
          declared = *bound;
          if (group && kind(name + 1) == l_square) {
            auto suffix = name + 1;
            const auto table = fixed_array(declared, suffix, ArraySite::object);
            if (!table) return std::unexpected(table.error());
            if (suffix + 1 != group->prototype_open) return failure(suffix, unsupported);
            declared = *table;
          }
          --pos;  // file_name leaves pos on the last token of the declarator.
          return name;
        }
      }
      const auto outer = declared;
      const auto site = object_name(in, declared, tokens, pos);
      if (!site) return failure(pos, kind(pos) == l_paren || (!is_typedef && pos != start) ? unsupported : missing);
      if (declared != outer && kind(pos + 1) == l_square) {
        const auto element = in.canonical(outer);
        if (!admitted_integer_object(in, element)) return failure(pos + 1, unsupported);
        auto suffix = pos + 1;
        const auto row = fixed_array(element, suffix, is_typedef ? ArraySite::alias : ArraySite::object, true);
        if (!row) return std::unexpected(row.error());
        if (!declarator_end(suffix) && (is_typedef || kind(suffix) != equal)) return failure(suffix, unsupported);
        declared = bind_row_pointer(in, declared, *row);
        pos = suffix - 1;
      }
      return *site;
    };
    if (is_typedef) {
      // A typedef introduces a synonym in the ordinary identifier namespace
      // (N3096 §6.7.8/3, N3220 §6.7.9/3). Preserve the written chain.
      // Each comma starts another declarator over the original
      // specifiers. Pointer qualifiers and bounds apply to that alias alone.
      // Bind the written specifier once, before any declarator adds a
      // name. Navigation follows each synonym, not the canonical tag.
      if (alias_specifier && (record_alias || record_pointer(in, **type))) {
        const auto& binding = typedefs.at(name_at(*alias_specifier));
        result.record_type_uses.emplace_back(*alias_specifier, binding.at.offset);
      }
      const bool named_union = record_kind == kw_union;
      const auto first = pos;
      for (;;) {
        const auto declarator = pos;
        auto alias_type = **type;
        // N3096 §§6.7.6.1, 6.7.8. A tag and its typedef supply the
        // same pointee. Derive each pointer from the original specifiers.
        if (record_alias && kind(pos) == star) {
          if (named_union) return failure(pos, unsupported_typedef_declarator);
          const auto start = pos;
          if (!pointer_declarator(in, alias_type, tokens, pos, RowPointers::reject, 1))
            return failure(start, unsupported_typedef_declarator);
        }
        const bool pointer_alias = record_pointer(in, alias_type);
        const bool factory = types.is_class(alias_type) && !named_union &&
                             grouped_function_pointer(tokens, pos).has_value();
        if (!factory && (record_alias || pointer_alias || enum_alias || function_alias) && kind(pos) != identifier)
          return failure(pos, unsupported_typedef_declarator);
        const auto site = file_name(alias_type, expected_typedef_name);
        if (!site) return std::unexpected(site.error());
        if (array_alias && alias_type != **type &&
            (kind(pos + 1) == l_square || !admitted_call_pointer(in, in.canonical(alias_type))))
          return failure(*site, unsupported_typedef_declarator);
        const u32 name_token = *site;
        ++pos;
        if ((pointer_alias || enum_alias || function_alias) && !declarator_end(pos))
          return failure(pos, unsupported_typedef_declarator);
        if (tag_specifier && kind(pos) != semi) return failure(pos, unsupported_typedef_declarator);
        if (is_gnu_attribute(pos)) {
          const auto attribute = pos;
          if (declarator != first) return failure(attribute, unsupported_typedef_declarator);
          if (!open_gnu_attribute() || kind(pos) != identifier) return failure(pos, invalid_gnu_typedef_mode_attribute);
          const auto mode_token = pos++;
          const auto spelling = region.name(tokens[mode_token]);
          if (spelling != "mode" && spelling != "__mode__") return failure(attribute, unsupported_typedef_declarator);
          if (kind(pos) != l_paren) return failure(pos, invalid_gnu_typedef_mode_attribute);
          ++pos;
          if (kind(pos) != identifier) return failure(pos, invalid_gnu_typedef_mode_attribute);
          const auto mode = region.name(tokens[pos]);
          if (mode != "word" && mode != "__word__") return failure(pos, unsupported_gnu_typedef_mode);
          ++pos;
          if (kind(pos) != r_paren) return failure(pos, invalid_gnu_typedef_mode_attribute);
          ++pos;
          if (kind(pos) == comma) return failure(pos, unsupported_typedef_declarator);
          if (!gnu_attribute_parens(r_paren)) return failure(pos, invalid_gnu_typedef_mode_attribute);
          if (kind(pos) != semi) return failure(pos, unsupported_typedef_declarator);

          // GCC 16.2 Common Attributes, mode. The verified native ABIs
          // use long rank and alignment. Normalize before checking repeats.
          const auto int_type = ast::builtin(in, ast::Builtin::int_);
          if (alias_specifier || name_token != declarator ||
              (alias_type != int_type && alias_type != ast::builtin(in, ast::Builtin::unsigned_int)))
            return failure(mode_token, unsupported_gnu_typedef_mode_base);
          if (!native_layout) return failure(mode_token, unsupported_gnu_typedef_mode_target);
          alias_type = ast::builtin(in, alias_type == int_type ? ast::Builtin::long_ : ast::Builtin::unsigned_long);
        } else if (kind(pos) == l_square) {
          // Naming a volatile integer array does not access an object.
          const auto element = types.innermost_array_element(in.canonical(alias_type));
          if (array_alias && !admitted_integer_object(in, element))
            return failure(name_token, unsupported_typedef_declarator);
          if (!admitted_integer_value(in, ast::without_cv(element)) && !admitted_array_element(in, element))
            return failure(pos, unsupported_array_typedef_element);
          const auto fixed = fixed_array(alias_type, pos, ArraySite::alias, admitted_integer_object(in, element));
          if (!fixed) return std::unexpected(fixed.error());
          alias_type = *fixed;
        }
        if (!declarator_end(pos)) return failure(pos, unsupported_typedef_declarator);
        const auto bound = declare_alias(name_token, alias_type);
        if (!bound) return std::unexpected(bound.error());
        // A later matching body keeps this first ordinary anchor (#3794).
        const bool points_to_record = record_pointer(in, alias_type);
        if ((types.is_class(alias_type) || points_to_record) && *bound != ast::EntityId::none) {
          const auto record = points_to_record ? ast::pointee_of(in, alias_type) : alias_type;
          result.records.push_back({in.canonical(record), *bound, name_token, name_token, {}, std::nullopt, name_token,
                                    named_union});
        }
        if (kind(pos++) == semi) break;
      }
      continue;
    }
    // N3096 §§6.7, 6.7.6.1. Each declarator starts from the original
    // specifiers. A star and its qualifiers apply only to this name.
    const u32 first = pos;
    // The specifiers belong to the declaration. Share the written
    // sites across all its declarators, even if only some define storage.
    std::shared_ptr<const std::vector<FileScopeObjectAlignment>> alignment_sites;
    if (alignment) alignment_sites = std::make_shared<const std::vector<FileScopeObjectAlignment>>(
        std::move(alignment_specifiers));
    std::shared_ptr<const std::vector<u32>> inline_sites;
    if (!inline_tokens.empty()) inline_sites = std::make_shared<const std::vector<u32>>(std::move(inline_tokens));
    for (;;) {
      auto object_type = array_alias ? in.canonical(**type) : **type;
      const auto declarator = pos;
      const auto base_type = object_type;
      // N3096 §§6.7.6.3, 6.9.1/3. A prototype needs only tag identity,
      // whether written directly or through a typedef. analyze_function
      // checks the visible layout at a definition before entering its body.
      // A direct pointer result can use the same complete tagless
      // referent as a parameter (N3096 §§6.7.6.1, 6.7.8/3).
      const bool direct = (kind(pos) == identifier && kind(pos + 1) == l_paren) || grouped_function_name(pos);
      // N3096 §§6.7.2.2, 6.9.2. Keep the nominal enum on the
      // declaration. Only scalar initialization uses its representation.
      const bool scalar_enum = enum_alias && kind(pos) == identifier &&
                               (declarator_end(pos + 1) || kind(pos + 1) == equal);
      if (enum_alias && !scalar_enum && !(direct ? direct_integer(base_type) : signature_integer(base_type)))
        return failure(pos, unsupported_enum_declarator);
      const bool enum_object = enum_alias && !direct && ast::cv_of(in.canonical(base_type)) == ast::Cv::none &&
                               (scalar_enum || pointer_object(pos));
      if (enum_alias && !direct && !enum_object) return failure(pos, unsupported_enum_declarator);
      if (enum_object && return_enum_typedef && declarator == first)
        result.record_type_uses.emplace_back(return_enum_typedef->use_token, return_enum_typedef->declaration_token);
      if (return_enum_typedef && direct) {
        // N3096 §6.7.6.3/4. Check even inherited qualifiers before
        // prototype normalization can erase them.
        if (ast::cv_of(in.canonical(object_type)) != ast::Cv::none)
          return failure(return_enum_typedef->use_token, unsupported_qualified_enum_result,
                         ast::Loc{source_item, return_enum_typedef->declaration_token});
      }
      // N3096 §6.7.8/3. A typedef preserves structure identity, even
      // without a tag. Only definitions require the visible layout.
      const bool record_object = record_alias && record_object_name(pos, base_type);
      const bool record_result = direct && (return_record_typedef || return_struct_tag);
      if (record_alias && !record_object && !record_result) {
        const bool direct_pointer = kind(pos + 1) == identifier &&
                                    (kind(pos + 2) == l_paren || kind(pos + 2) == equal);
        if (return_record_typedef && (kind(pos) != star || !struct_referent(base_type, direct_pointer)))
          return failure(declarator == first ? begin : pos, unsupported_record_use);
        if (kind(pos) != star) return failure(pos, unsupported_record_return_type);
        if (kind(pos + 1) != identifier && !grouped_function_name(pos + 1))
          return failure(pos + 1, unsupported_declarator);
      }
      // N3096 §6.7.6.3. Only a file-scope function declarator
      // may opt into this form. Keep the parser at its real name so
      // both parameter lists are consumed once, in source order.
      const bool factory = kind(pos) == l_paren && kind(pos + 1) == star &&
                           kind(pos + 2) == identifier && kind(pos + 3) == l_paren;
      if (factory) {
        const auto leaf = in.canonical(object_type);
        if (ast::cv_of(leaf) != ast::Cv::none || !ast::builtin_of(in, leaf))
          return failure(pos, unsupported_declarator);
        pos += 2;
      }
      const auto site = file_name(object_type, declarator == first ? expected_function_name : expected_object_declarator);
      if (!site) return std::unexpected(site.error());
      const bool is_function = kind(pos + 1) == l_paren;
      if (alignment) {
        if (is_function) return failure(alignment->token, invalid_alignment_declaration);
        const auto canonical = in.canonical(object_type);
        if ((!declarator_end(pos + 1) && kind(pos + 1) != equal) || ast::cv_of(canonical) != ast::Cv::none)
          return failure(alignment->token, unsupported_aligned_object);
        // N3096 §6.7.5/5. Validate against the visible type layout.
        // The request changes storage placement only, never the tag.
        u32 natural = 0;
        if (record_object) {
          const auto* definition = visible_record(canonical, true);
          if (!definition || definition->copy_limits.flexible)
            return failure(alignment->token, unsupported_aligned_object);
          natural = definition->placement.align;
        } else {
          const auto builtin = ast::builtin_of(in, canonical);
          if (!builtin || (*builtin != ast::Builtin::int_ && *builtin != ast::Builtin::char_))
            return failure(alignment->token, unsupported_aligned_object);
          natural = target[*builtin].align;
        }
        if (alignment->bytes && alignment->bytes < natural)
          return failure(alignment->token, alignment_below_natural);
      }
      // N3096 §§6.2.5, 6.7.6.1, 6.9.2. A pointer is complete even
      // before its referent. Tentative pointers use scalar zero-fill.
      // N3096 §6.7.2.3 example 3. In "struct tnode s, *sp"
      // the star belongs to sp alone. Each declarator starts from base_type.
      // A pointer typedef has already applied the star. Preserve any
      // top-level qualifiers until lvalue conversion in the controller.
      const bool external_alias = storage == ast::Storage::extern_ && record_pointer(in, base_type) &&
                                  declarator == *site && declarator_end(pos + 1);
      const bool bare_pointer = external_alias || (pointer_object(declarator) &&
          (record_kind == kw_struct || (declarator == first && kind(declarator + 2) == semi &&
                                        storage == ast::Storage::extern_ &&
                                        (record_alias || ast::builtin_of(in, base_type).has_value()))));
      const bool literal_pointer = record_alias && !record_object && kind(pos + 1) == equal &&
                                   record_pointer(in, object_type);
      if (record_alias && !record_object && !is_function && !bare_pointer && !literal_pointer)
        return failure(*site, unsupported_record_use);
      if ((record_object || literal_pointer || bare_pointer) && declarator == first) {
        const auto& spelling = return_struct_tag ? return_struct_tag : return_record_typedef;
        if (spelling) result.record_type_uses.emplace_back(spelling->use_token, spelling->declaration_token);
      }
      if (always_inline && !is_function)
        return failure(always_inline->introducer, unsupported_gnu_always_inline_position);
      if (inline_sites && !is_function) return failure(inline_sites->front(), inline_requires_function);
      // A qualifier after the last star belongs to the result itself.
      // Earlier ones belong to the object it points to (N3096 §6.7.6.1).
      const bool extern_array = storage == ast::Storage::extern_ && kind(pos + 1) == l_square;
      const bool callback = callback_object(in.canonical(object_type)) && !types.is_volatile(in.canonical(object_type));
      if (!extern_array && !callback && object_type != base_type && ast::cv_of(object_type) != ast::Cv::none &&
          (is_function || !admitted_call_pointer(in, in.canonical(object_type)))) {
        auto qualifier = *site - 1;
        while (qualifier > declarator && kind(qualifier - 1) != star) --qualifier;
        return failure(qualifier, unsupported_declarator);
      }
      if (is_function) {
        // Multiple declarators can share one written result specifier.
        if (return_struct_tag && (result.result_struct_tags.empty() ||
            result.result_struct_tags.back().use_token != return_struct_tag->use_token))
          result.result_struct_tags.push_back(*return_struct_tag);
        if (array_alias) return failure(pos, unsupported_declarator);
        const auto function = analyze_function(object_type, storage, *site, declarator == first ? written_begin : declarator,
                                               declarator == first, inline_sites, always_inline, return_struct_tag,
                                               return_record_typedef, return_enum_typedef,
                                               factory ? PrototypeForm::returning_callback : PrototypeForm::direct);
        if (!function) return std::unexpected(function.error());
        if (kind(pos - 1) == comma) continue;
        break;
      }
      const u32 name_token = *site;
      const auto name = name_at(name_token);
      if (const auto prior = lookup_enumerator(name)) return failure(name_token, enumerator_name_conflict, prior);
      ++pos;
      const bool suffix = kind(pos) == l_square;
      const bool array = ast::is_array(in, object_type) || suffix;
      const auto* prior = linked_object(name);
      const auto linkage = file_scope_linkage(ast::DeclKind::variable, storage,
                                              prior ? prior->linkage : ast::Linkage::external);
      if (array) {
        // N3096 §6.7.6.2/1,4,6, N3220 §6.7.7.3/1,4,6. Check the
        // magnitude before conversion to size_t or native data allocation.
        const bool internal = linkage == ast::Linkage::internal;
        const auto element = types.innermost_array_element(in.canonical(object_type));
        const auto base = ast::builtin_of(in, element);
        // N3096 §§6.7.6.1–2, 6.9.2. Declaring an array requires
        // layout, not a load. Preserve cv on the element separately
        // from cv on its pointee. Decay adds one pointer level.
        // N3096 §§6.7.6.2, 6.7.10. Each callback element uses the
        // same symbolic address or null value as a scalar slot. The
        // array supplies the stride, never the function itself.
        const bool callbacks = callback_object(element) && !types.is_volatile(element);
        const bool pointer_array = ast::is_pointer(in, element) && pointer_depth(in, element) < max_pointer_depth &&
                                   !unsupported_leaf(element);
        const bool layout_only = pointer_array && !admitted_call_pointer(in, element);
        // N3096 §§6.2.5, 6.7.6.2. Use the same ordinary integer
        // element types as block statics, preserving element qualification.
        // N3096 §§6.2.5, 6.7.2.1, 6.7.6.2. A fixed array needs
        // the padded stride at its declaration, including for extern.
        std::optional<ast::Placed> row;
        if (record_object) {
          const auto* definition = visible_record(element);
          if (!definition || definition->copy_limits.flexible || definition->copy_limits.volatile_member ||
              ast::cv_of(element) != ast::Cv::none || !suffix || kind(pos + 1) == r_square)
            return failure(pos, unsupported_declarator);
          row = definition->placement;
        }
        const bool integer_array = admitted_integer_object(in, element);
        if (array_alias && suffix && (!integer_array || types.array_rank(object_type) >= max_fixed_array_rank))
          return failure(pos, unsupported_declarator);
        bool character_array = integer_array && base && sema::ordinary_string_element(*base);
        const bool table = integer_array && ast::cv_of(element) == ast::Cv::const_;
        if ((!integer_array && !pointer_array && !callbacks && !row) ||
            (layout_only && (!extern_array || kind(pos + 1) == r_square))) {
          // Diagnose conflicting elements (including qualification)
          // before constructing an invalid type such as void[1].
          if (prior && in.types.is<ast::TArray>(prior->type) &&
              !in.same_type(types.rec(prior->type).inner, element))
            return failure(name_token, incompatible_object_type,
                           ast::Loc{source_item, prior->first_bound.value_or(prior->first_token)});
          return failure(pos, unsupported_declarator);
        }
        if (suffix && kind(pos + 1) == r_square) {
          // A hidden block declaration constrains compatibility, but
          // cannot supply a visible file-scope extent (N3096 §6.2.7/4).
          if (block_only.contains(name)) return failure(pos, unsupported_declarator);
          const auto open = pos;
          pos += 2;
          auto inner = in.canonical(object_type);
          if (types.is_array(inner)) character_array = false;
          if (kind(pos) == l_square) {
            if (!integer_array) return failure(pos, unsupported_declarator);
            const auto row = fixed_array(inner, pos, ArraySite::object, true, 1);
            if (!row) return std::unexpected(row.error());
            inner = *row;
            character_array = false;
          }
          const bool complete = prior && prior->first_bound;
          // N3096 §6.9.2/3. An internal tentative definition needs a
          // complete composite type here, before end-of-TU completion.
          if (internal && !complete && declarator_end(pos))
            return failure(open, incomplete_internal_tentative_array);
          object_type = types.array_unknown(inner);
        } else {
          const auto start = suffix ? pos + 1 : name_token;
          if (suffix) {
            const auto fixed = fixed_array(in.canonical(object_type), pos, ArraySite::object, integer_array,
                                           0, row ? &*row : nullptr);
            if (!fixed) return std::unexpected(fixed.error());
            object_type = *fixed;
          }
          if (types.is_array(types.rec(object_type).inner)) character_array = false;
          // Read-only data needs real bytes. Charge each definition once,
          // sharing the TU storage budget with initialized block statics.
          if (internal && ast::cv_of(element) == ast::Cv::const_ && !prior && !charge_image(object_type))
            return failure(start, static_array_budget_exceeded);
        }
        // An initializer would turn even an extern declaration into a definition.
        if (layout_only && !declarator_end(pos)) return failure(pos, unsupported_declarator);
        if (!declarator_end(pos)) {
          if (kind(pos) != equal || (!table && !character_array && kind(pos + 1) != l_brace))
            return failure(pos, unsupported_declarator);
        }
      }
      if (!declarator_end(pos) && kind(pos) != equal) return failure(pos, unsupported_declarator);
      // N3096 §§6.2.7/3–4, 6.7/4. Preserve the enum witness even
      // when the first declaration used the compatible integer.
      if (enum_object) first_enum_object.try_emplace(name, name_token);
      std::optional<ast::QualType> composite;
      if (prior && !ast::is_void(in, object_type) && !in.same_type(prior->type, object_type) &&
          !types.differs_only_by_missing_array_bound(prior->type, object_type)) {
        if (!array && !block_only.contains(name))
          composite = enum_composite(in, compatibility, signature_integer,
                                     in.canonical(prior->type), in.canonical(object_type));
        if (!composite) {
          const auto witness = first_enum_object.find(name);
          const auto previous = array ? prior->first_bound.value_or(prior->first_token)
              : enum_object && witness->second != name_token ? witness->second : prior->first_token;
          return failure(name_token, incompatible_object_type, ast::Loc{source_item, previous});
        }
        // The admitted enum objects use zero-filled tentative storage.
        if (prior->initializer || kind(pos) == equal) return failure(pos, unsupported_object_initializer);
      }
      const auto canonical = in.canonical(object_type);
      // N3096 §§6.7.8, 6.9.2. Admit callback typedef objects without
      // admitting function pointers to the object arithmetic domain.
      if (!array && !bare_pointer && !literal_pointer && !record_object && !enum_object && !callback &&
          !admitted_scalar_object(in, canonical))
        return failure(pos, unsupported_declarator);
      // Mixed linkage in one TU is undefined, not a constraint (§6.2.2/7).
      if (prior && prior->linkage != linkage)
        return failure(name_token, unsupported_mixed_object_linkage, ast::Loc{source_item, prior->first_token});
      if (const auto alias = typedefs.find(name); alias != typedefs.end())
        return failure(name_token, object_name_conflict, alias->second.at);
      if (const auto function = functions.lookup(name))
        return failure(name_token, object_name_conflict, function->first.at);
      if (const auto function = block_functions.lookup(name))
        return failure(name_token, object_name_conflict, function->first.at);
      auto& declared = declare_object(name, object_type, linkage, name_token);
      // Earlier DeclRefs keep the type visible at their source position.
      if (composite) declared.type = *composite;
      const bool explicit_definition = kind(pos) == equal;
      // Matching requests can describe the same allocation. An unannotated
      // extern adds no request. Keep written zero distinct from absence
      // (N3096 §6.7.5/7–8, N3220 §6.7.6/7–8).
      if (alignment) {
        if (declared.alignment && declared.alignment->bytes != alignment->bytes)
          return failure(alignment->token, unsupported_alignment_redeclaration,
                         ast::Loc{source_item, declared.alignment->token});
        if (declared.initializer && !declared.alignment)
          return failure(alignment->token, unsupported_alignment_redeclaration,
                         ast::Loc{source_item, declared.initializer->definition_token});
        if (!declared.alignment || explicit_definition) declared.alignment = alignment;
        declared.written_alignments.push_back({name_token, alignment_sites});
      } else if (explicit_definition && declared.alignment) {
        return failure(name_token, unsupported_alignment_redeclaration,
                       ast::Loc{source_item, declared.alignment->token});
      }
      block_only.erase(name);
      // The composite type keeps the first visible bound in either order
      // (N3096 §6.2.7/3–4, N3220 §6.2.7/3,5). Earlier uses keep their type.
      if (array && !declared.first_bound && types.rec(canonical).bound_value != ast::ConstId::none) {
        declared.type = object_type;
        declared.first_bound = name_token;
      }
      // An initializer defines the object, including with extern. Otherwise
      // only extern is non-tentative (N3096 §6.9.2/1–2, N3220 §6.9.3/1–2).
      if (kind(pos) == equal) {
        if (declared.initializer)
          return failure(name_token, duplicate_initialized_object,
                         ast::Loc{source_item, declared.initializer->definition_token});
        const u32 initializer = ++pos;
        if (record_object) {
          const auto value = record_initializer(canonical, pos);
          if (!value) return std::unexpected(value.error());
          declared.initializer = FileScopeIntInitializer{name_token, *value};
        } else if (array && kind(pos) == l_brace && kind(pos + 1) == r_brace) {
          // N3096 §6.7.10/4,11 and N3220 §6.7.11. The composite type
          // must be complete here. End-of-TU completion is too late.
          if (!declared.first_bound) return failure(pos, empty_initializer_for_incomplete_array);
          pos += 2;
          if (!declarator_end(pos)) return failure(pos, unsupported_object_initializer);
          // A real definition (even with extern), with the same compact
          // zero-fill storage as a tentative array of the composite type.
          declared.initializer = FileScopeIntInitializer{name_token, ast::ConstId::none};
        } else if (array) {
          const auto value = static_array_list(declared, name_token, pos, declared.type, false, ast::ConstId::none);
          if (!value) return std::unexpected(value.error());
          declared.initializer = FileScopeIntInitializer{name_token, *value};
        } else {
          const auto range = scalar_initializer_range(tokens, initializer);
          if (!range) return failure(range.error(), unsupported_object_initializer);
          pos = range->next;
          if (!declarator_end(pos)) return failure(pos, unsupported_object_initializer);
          const auto first = range->begin;
          std::optional<FileScopeIntObject> backing;
          std::optional<StaticLiteral> literal;
          if (const auto token = ast::is_pointer(in, canonical) && kind(first) == amp
                                     ? file_literal_type(first + 1, range->end) : std::nullopt) {
            auto object = file_literal(name, first + 1, *token, range->end);
            if (!object) return std::unexpected(object.error());
            backing = std::move(*object);
            const ast::ExprInfo info{backing->type, ast::ValueCategory::lvalue, 0};
            literal.emplace(StaticLiteral{first + 1, range->end, {info, backing->entity}});
          }
          if (literal_pointer && !backing) return failure(first, unsupported_object_initializer);
          // N3096 §§6.6, 6.7.10. The shared constant evaluator
          // converts to the integer representation just as for a
          // scalar field. Keep a written zero as an explicit definition.
          auto destination = canonical;
          if (scalar_enum) {
            const auto integer = object_integer(canonical);
            if (!integer) return failure(first, unsupported_object_initializer);
            destination = *integer;
          }
          const auto value = file_scalar(destination, *range, false, literal ? &*literal : nullptr);
          if (!value) return std::unexpected(value.error());
          declared.initializer = FileScopeIntInitializer{name_token, *value};
          // Appending may invalidate declared. Finish using it first.
          if (backing) result.objects.push_back(std::move(*backing));
        }
      } else if (storage != ast::Storage::extern_) {
        if (!declared.first_tentative) declared.first_tentative = name_token;
        if (!alignment && !declared.first_unaligned_tentative)
          declared.first_unaligned_tentative = name_token;
      }
      if (kind(pos++) == semi) break;
    }
  }
  if (earlier_alias_published)
    std::ranges::sort(result.standalone_aliases, {}, &FileScopeTypeAlias::first_token);
  // A later declaration can introduce the group's first enum. Preserve
  // the visible type and location saved at each earlier declaration.
  if (!enum_integers.empty())
    for (auto& function : result.functions)
      function.enum_prototype_group = functions.lookup(function.name)->first_enum_component.has_value();
  // N3096 §§6.2.1, 6.2.2, 6.9. A used block prototype can name
  // an external definition in a different TU. Publish the same entity
  // after lookup is finished so its name never acquires file scope.
  const auto file_count = result.functions.size();
  for (const auto& entry : block_uses) {
    const auto name = entry.first;
    if (functions.lookup(name)) continue;
    const auto group = *block_functions.lookup(name);
    const auto token = group.first.at.offset;
    const auto& declaration = block_declarations.at(name);
    const auto ret = in.types.get<ast::TFunction>(in.canonical(declaration.type)).ret;
    result.functions.push_back({name, declaration, group, token, token + 1, std::nullopt, ret});
  }
  // Block names have distinct source offsets. Preserve the order of
  // file declarators that share a declaration's first token.
  if (file_count != result.functions.size())
    std::ranges::stable_sort(result.functions, {}, &FileScopeFunction::begin);
  // An internal function used in a call or stored by address needs a definition in this translation unit.
  // A later definition suffices (N3096 §6.9/3, N3220 §6.9.1/3).
  for (const auto& [name, token] : internal_function_uses) {
    const auto group = functions.lookup(name);
    if (group && !group->definition) return failure(token, missing_internal_function_definition, group->first.at);
  }
  // Only an unresolved tentative definition acquires the one-element
  // bound at the end of the TU (N3096 §6.9.2/2,5, N3220 §6.9.3/2,5).
  for (auto& object : result.objects) {
    if (!object.initializer && object.alignment && object.first_tentative) {
      // An explicit definition can settle earlier bare tentatives. Without
      // one, defer mixed written and unwritten requirements for storage.
      const auto unaligned = object.first_unaligned_tentative;
      if (unaligned)
        return failure(std::max(object.alignment->token, *unaligned), unsupported_alignment_redeclaration,
                       ast::Loc{source_item, std::min(object.alignment->token, *unaligned)});
    }
    // Charge the final tentative definition once. An explicit initializer
    // has already paid for the complete image, including trailing padding.
    if (object.first_tentative && !object.initializer && types.is_class(object.type)) {
      const auto* record = visible_record(object.type, true);
      if (!record) return failure(*object.first_tentative, unsupported_record_use);
      if (record->placement.size > remaining_table_bytes)
        return failure(*object.first_tentative, record->union_ ? static_union_budget_exceeded
                                                               : static_record_budget_exceeded);
      remaining_table_bytes -= record->placement.size;
    }
    if (!in.types.is<ast::TArray>(object.type)) continue;
    const auto array = types.rec(object.type);
    // N3096 §6.9.2. Charge the final tentative definition once,
    // after an initialized declaration could have replaced it.
    if (object.first_tentative && !object.initializer && types.is_class(array.inner)) {
      const auto* record = visible_record(array.inner);
      if (!record || !array.bound || record->placement.size > remaining_table_bytes / array.bound)
        return failure(*object.first_tentative, static_record_budget_exceeded);
      remaining_table_bytes -= array.bound * record->placement.size;
    }
    if (object.first_tentative && !object.initializer && array.bound_value == ast::ConstId::none)
      object.type = types.array(array.inner, 1);
    // A read-only external table with compact zero initialization needs
    // real bytes too. Charge only the final definition, after composing
    // bounds, never a declaration-only extern or an already paid list.
    if (object.linkage == ast::Linkage::external && (object.first_tentative || object.initializer) &&
        (!object.initializer || object.initializer->value == ast::ConstId::none) &&
        ast::cv_of(types.innermost_array_element(object.type)) == ast::Cv::const_ && !charge_image(object.type))
      return failure(object.first_bound.value_or(object.first_token), static_array_budget_exceeded);
  }
  return result;
}

std::string describe(const TranslationUnitFailure& failure) {
  if (const auto* format = std::get_if<GnuFormatError>(&failure)) {
    const auto name = format->family == GnuFormatFamily::printf ? "printf" : "scanf";
    using enum GnuFormatError::Reason;
    switch (format->reason) {
      case string_index: return std::format("GNU {} format string index is outside the fixed parameter list", name);
      case string_type: return std::format("GNU {} format string index must select a pointer to char", name);
      case variadic_index:
        return std::format("a positive C GNU {} format check index must select the first variadic argument", name);
      case unsupported_va_list:
        return std::format("C GNU {} format index zero requires a nonvariadic prototype with a supported trailing va_list parameter",
                           name);
    }
  }
  constexpr auto excess_elements = "excess elements in C array initializer";
  if (const auto* enumeration = std::get_if<EnumeratorEvaluationError>(&failure))
    return "C enumerator value is not an integer constant expression: " + enumeration->detail;
  if (const auto* bound = std::get_if<MemberArrayBoundEvaluationError>(&failure))
    return "C array member bound is not an integer constant expression: " + bound->detail;
  if (const auto* initializer = std::get_if<ObjectInitializerError>(&failure)) {
    if (initializer->address) return "C address initializer: " + initializer->detail;
    return "C file-scope initializer is not an integer constant expression: " + initializer->detail;
  }
  if (const auto* assertion = std::get_if<StaticAssertionError>(&failure)) {
    using enum StaticAssertionError::Kind;
    switch (assertion->kind) {
      case ineligible: return "invalid C integer constant expression in static assertion" + assertion->detail;
      case unsupported: return "unsupported C integer constant expression in static assertion" + assertion->detail;
      case evaluation: return "C static assertion is not an integer constant expression: " + assertion->detail;
      case failed: return "static assertion failed" + diagnostics::display_diagnostic_text(assertion->detail);
    }
  }
  if (const auto* problem = std::get_if<TranslationUnitProblem>(&failure)) {
    using enum TranslationUnitProblem;
    switch (*problem) {
      case expected_assertion_open_paren: return "expected '(' after C static_assert";
      case expected_assertion_close_paren: return "expected ')' after C static assertion condition or message";
      case expected_assertion_end: return "expected ';' after C static assertion";
      case unsupported_assertion_message: return "C static assertion message needs an ordinary string literal";
      case empty_translation_unit: return "C translation unit requires an external declaration";
      case missing_type_specifier: return "expected a supported C type specifier";
      case missing_declaration_after_gnu_extension: return "expected a C external declaration after '__extension__'";
      case repeated_storage_class: return "repeated C storage-class specifier";
      case unsupported_declaration_specifier: return "unsupported C declaration specifier";
      case unsupported_declarator: return "unsupported C declarator";
      case unsupported_record_member: return "expected a supported C record member type";
      case function_member_type: return "C record member cannot have function type";
      case incomplete_record_member: return "C record member has incomplete type";
      case record_nesting_too_deep: return "C structure nesting by value exceeds 64 levels";
      case unsupported_unnamed_bit_field: return "C structure with only unnamed bit-fields is not supported";
      case invalid_padding_width: return "unnamed C bit-field width exceeds its declared type width";
      case unsupported_union_bit_field: return "unnamed C union bit-fields are not supported";
      case unsupported_bit_field_target: return "C bit-field layout is unavailable on this target";
      case unsupported_bit_field_type:
        return "C bit-fields currently require a directly written bool, signed int, unsigned int or plain int base";
      case unsupported_bit_field_width: return "C bit-field width requires a supported integer constant expression";
      case invalid_bit_field_width: return "named C bit-field width must be positive and not exceed its declared type width";
      case variably_modified_member: return "a C structure or union member cannot have variably modified type";
      case unsupported_member_array_bound: return "C array member bound requires a supported integer constant expression";
      case flexible_member_in_union: return "a flexible array cannot be a member of a C union";
      case flexible_member_without_prefix: return "a flexible array requires at least one earlier named C structure member";
      case unsupported_flexible_member: return "a flexible array must be the final C structure member";
      case flexible_record_element: return "C structure member cannot contain a flexible array through a record";
      case unsupported_member_array_rank: return "unsupported C member array rank for this element type";
      case expected_member_array_close: return "expected ']' after C array member bound";
      case unsupported_member_declarator: return "expected one named C record member followed by ';'";
      case duplicate_member: return "duplicate C record member name";
      case unsupported_record_layout: return "unsupported C record layout";
      case conflicting_tag_kind: return "a C tag is used with a different tag kind";
      case unsupported_fixed_enum_base: return "unsupported C fixed enum underlying type specifier";
      case invalid_fixed_enum_base: return "C fixed enum underlying type must be an integer type other than an enum or _BitInt";
      case incompatible_fixed_enum_base: return "incompatible underlying type in a C fixed enum redeclaration";
      case incompatible_enum_definition: return "incompatible definition of C enum tag";
      case fixed_enumerator_out_of_range: return "C enumerator value is not representable in the fixed underlying type";
      case fixed_enumerator_successor_overflow: return "implicit C enumerator exceeds the fixed underlying type";
      case unsupported_fixed_enum_declarator: return "a C enum declaration with an explicit underlying type and a declarator requires an enumerator list";
      case unsupported_enum_target: return "the C enum definition is unsupported for this target";
      case expected_enumerator: return "expected a C enumerator name";
      case enumerator_name_conflict: return "a C enumerator and another ordinary declaration use the same name";
      case expected_alignment_open_paren: return "expected '(' after C alignment specifier";
      case expected_alignment_close_paren: return "expected ')' after C alignment operand";
      case unsupported_alignment_operand:
        return "C alignment requires a supported integer constant expression or builtin type name";
      case invalid_alignment_type: return "C alignment requires a complete object type";
      case invalid_alignment_value: return "C alignment must be zero or a positive power of two";
      case unsupported_alignment_value: return "C file-scope alignment above 32 bytes is unsupported";
      case invalid_alignment_declaration:
        return "C alignment specifier cannot appear on a typedef, function or register declaration, or on a bit-field";
      case unsupported_aligned_object:
        return "C file-scope alignment is currently supported only on plain int, char and supported structure objects";
      case alignment_below_natural: return "C alignment is less strict than the natural alignment of the object type";
      case unsupported_alignment_redeclaration: return "C object redeclarations with differing written alignment are unsupported";
      case invalid_enumerator_value: return "invalid C integer constant expression in enumerator";
      case unsupported_enumerator_value: return "unsupported value or separator in a C enum";
      case unsupported_qualified_enum_result: return "C enum result qualifiers are unsupported in prototypes";
      case enumerator_out_of_range: return "this C nonfixed enum currently requires values representable by int";
      case unsupported_enum_declarator: return "expected a standalone C enum definition or a supported enum typedef";
      case incompatible_union_definition: return "incompatible definition of C union tag";
      case incompatible_struct_definition: return "incompatible definition of C structure tag";
      case unsupported_record_use: return "unsupported use of a C record type";
      case unsupported_record_return_type: return "unsupported C record return type";
      case unknown_return_struct_tag: return "C prototype return pointer requires a previously visible struct tag";
      case expected_typedef_name: return "expected a C typedef name";
      case restricted_function_pointer: return "restrict cannot qualify a C function pointer";
      case unsupported_typedef_declarator: return "unsupported C typedef declarator";
      case invalid_gnu_typedef_mode_attribute: return "malformed GNU C typedef mode attribute";
      case unsupported_gnu_typedef_mode: return "only GNU word mode is supported on a C typedef";
      case unsupported_gnu_typedef_mode_base:
        return "GNU word mode is supported only on a bare C typedef of unqualified int or unsigned int";
      case unsupported_gnu_typedef_mode_target: return "GNU word-mode C typedefs are unsupported on this target";
      case unsupported_builtin_va_list_use: return "C builtin va_list is supported only in bare typedefs";
      case unsupported_array_typedef_element: return "C array typedef requires a supported integer or pointer element type";
      case expected_array_typedef_bound: return "C array typedef currently requires a written fixed bound";
      case expected_array_typedef_close_bracket: return "expected ']' after C array typedef bound";
      case unsupported_array_typedef_bound: return "C array typedef bound needs a supported integer constant expression";
      case undeclared_array_typedef_bound_name: return "use of an undeclared name in a C array typedef bound";
      case nonpositive_array_typedef_bound: return "C array typedef bound must be positive";
      case array_typedef_bound_too_large: return "C array typedef bound exceeds the target object-size limit";
      case conflicting_typedef_type: return "conflicting types for C typedef";
      case ordinary_name_conflict: return "C typedef and function use the same name";
      case expected_object_declarator: return "expected a C object declarator after comma";
      case expected_function_name: return "expected a C function name";
      case inline_requires_function: return "C inline requires a function declaration";
      case hosted_inline_main: return "hosted C main cannot be declared inline";
      case unsupported_external_inline: return "C inline with external linkage is unsupported";
      case missing_internal_function_definition: return "used internal C function needs a definition in this translation unit";
      case expected_declaration_end: return "expected ';' or a C function body";
      case invalid_gnu_function_attribute: return "malformed GNU attribute list on a C function";
      case unsupported_gnu_function_attribute: return "unsupported GNU attribute on a C function";
      case invalid_gnu_asm_label: return "malformed C function asm label";
      case invalid_gnu_asm_label_string: return "C function asm label requires an ordinary nonempty string without NUL";
      case unsupported_gnu_asm_label_position:
        return "C function prototype accepts one asm label before its trailing attributes";
      case unsupported_gnu_malloc_arguments: return "GNU malloc with deallocator arguments is not supported on C prototypes";
      case unsupported_gnu_malloc_result: return "GNU malloc on a nonpointer C prototype is not supported";
      case gnu_nothrow_arguments: return "the GNU nothrow attribute takes no arguments";
      case gnu_noreturn_arguments: return "the GNU noreturn attribute takes no arguments";
      case gnu_warn_unused_result_arguments:
        return "the GNU warn_unused_result attribute currently takes no arguments";
      case unsupported_gnu_warn_unused_result_void_return:
        return "the GNU warn_unused_result attribute requires a non-void result";
      case gnu_pure_arguments: return "the GNU pure attribute takes no arguments";
      case unsupported_gnu_pure_void_return: return "GNU pure on a C function returning void is not supported";
      case gnu_const_arguments: return "the GNU const attribute takes no arguments";
      case unsupported_gnu_const_void_return: return "GNU const on a C function returning void is not supported";
      case unsupported_gnu_nonnull_arguments:
        return "GNU nonnull currently requires explicit integer literal parameter indices";
      case gnu_nonnull_parameter_index: return "GNU nonnull parameter index is outside the explicit parameter list";
      case gnu_nonnull_parameter_type: return "GNU nonnull parameter index must select a pointer parameter";
      case invalid_gnu_format_arguments: return "GNU format requires a selector and two integer literal indices";
      case unsupported_gnu_format_selector: return "unsupported GNU format selector on a C prototype; use printf or scanf";
      case unsupported_gnu_function_attribute_position:
        return "GNU function attributes are supported on C prototypes before a definition";
      case unsupported_gnu_always_inline_position:
        return "GNU C always_inline is supported only as one prefix on an explicitly inline definition with internal linkage";
      case gnu_always_inline_arguments: return "the GNU C always_inline attribute takes no arguments";
      case object_name_conflict: return "C object and a different ordinary declaration use the same name";
      case unsupported_mixed_object_linkage:
        return "mixed internal and external linkage for a C object is unsupported";
      case incompatible_object_type: return "incompatible declarations of C object";
      case unsupported_object_array_bound: return "C object array bound requires a supported integer constant expression";
      case incomplete_internal_tentative_array:
        return "C static array tentative definition requires a complete type";
      case empty_initializer_for_incomplete_array: return "an incomplete C array cannot have an empty initializer";
      case unsupported_string_array_initializer: return "expected an ordinary C string literal initializer";
      case string_array_too_short: return "C character array is too small for the string contents";
      case unsupported_static_const_array_initializer:
        return "C array initializer currently needs a nonempty braced list of integer constant expressions";
      case expected_array_designator_index: return "expected an integer constant expression in a C array designator";
      case expected_array_designator_close: return "expected ']' after C array designator index";
      case expected_array_designator_equal: return "expected '=' after C array designator";
      case negative_array_designator: return "C array designator index must be nonnegative";
      case array_designator_out_of_bounds: return "C array designator index exceeds the last array index";
      case expected_array_initializer_element: return "expected a C array initializer element";
      case expected_array_initializer_separator: return "expected ',' or '}' after C array initializer element";
      case expected_array_initializer_end: return "expected ',' or ';' after C array initializer";
      case excess_array_initializer_elements: return excess_elements;
      case invalid_object_initializer_literal: return "invalid C integer literal in file-scope initializer";
      case unsupported_array_initializer_literal: return "unsupported C integer literal in array initializer";
      case dense_array_initializer_too_large: return "C array initializer exceeds the dense materialization limit";
      case static_array_budget_exceeded: return "C static array exceeds the remaining translation-unit storage budget";
      case invalid_object_array_bound: return "a C array bound must be positive";
      case object_array_bound_too_large: return "C array exceeds the target object-size limit";
      case static_union_budget_exceeded: return "C union initializer exceeds the remaining translation-unit storage budget";
      case static_record_budget_exceeded: return "C struct initializer exceeds the remaining translation-unit storage budget";
      case expected_initializer_member: return "expected a C member name after '.' in initializer";
      case unknown_union_initializer_member: return "no such C union member in initializer";
      case excess_union_initializer_elements: return "excess elements in C union initializer";
      case unknown_initializer_member: return "no such C struct member in initializer";
      case expected_designator_equal: return "expected '=' after C member designator";
      case excess_record_initializer_elements: return "excess elements in C struct initializer";
      case unsupported_object_initializer: return "unsupported C file-scope initializer";
      case invalid_object_initializer: return "invalid C constant expression in file-scope initializer";
      case duplicate_initialized_object: return "redefinition of initialized C object";
    }
  }
  if (const auto* problem = std::get_if<BuiltinSpecifierError>(&failure))
    return problem->problem == BuiltinSpecifierProblem::repeated
        ? "repeated C type specifier" : "incompatible C type specifiers";
  if (const auto* problem = std::get_if<FunctionDeclarationError>(&failure)) {
    using enum FunctionDeclarationProblem;
    switch (problem->problem) {
      case unsupported_type: return "unsupported C function type";
      case unsupported_storage: return "unsupported C function storage class";
      case conflicting_linkage: return "conflicting linkage for C function";
      case incompatible_type: return "incompatible declarations of C function";
      case unsupported_asm_label_scope: return "C function asm labels are supported only on external prototypes";
      case conflicting_asm_label: return "conflicting C function asm label";
      case asm_label_after_use: return "first C function asm label must precede its first use or definition";
      case duplicate_definition: return "redefinition of C function";
      case unsupported_enum_prototype_definition:
        return "mixed C enum definitions require an int-compatible result and at most one int-compatible parameter";
      case unsupported_enum_prototype_after_use:
        return "unsupported change to a C enum signature after a use of the function";
      case conflicting_gnu_purity: return "combining GNU const and pure on the same C function is unsupported";
    }
  }
  if (const auto* problem = std::get_if<PrototypeError>(&failure)) {
    using enum PrototypeProblem;
    switch (problem->problem) {
      case repeated_parameter_name: return "duplicate C parameter name";
      case invalid_void_parameter: return "invalid void parameter";
      case invalid_array_element_type: return "invalid C array parameter element type";
      case array_bound_too_large: return "C array exceeds the target object-size limit";
      case invalid_array_bound: return "C array parameter bound must be positive";
      case unsupported_array_bound: return "unsupported C prototype array bound or qualifier";
      case unsupported_parameter_restrict:
        return "C restrict is supported only on the outermost pointer in a direct prototype parameter";
      case unsupported_va_list_parameter:
        return "C va_list parameters currently require a bare parameter in a direct nonvariadic declaration";
      case restricted_callback_pointer: return "restrict cannot qualify a C function pointer";
      case unsupported_callback_signature: return "unsupported C callback signature";
      case incomplete_record_value_parameter_definition:
        return "incomplete by-value record parameter in C function definition";
      case unsupported_enum_pointer_parameter_definition:
        return "C functions with a pointer to an enum parameter are currently supported only in prototypes";
      case unsupported_record_value_parameter_definition:
        return "unsupported by-value record parameter in C function definition";
      case unsupported_callback_parameter_definition:
        return "unnamed grouped C callback parameters are unsupported in definitions";
      case unsupported_restrict_parameter_definition:
        return "restrict-qualified parameters are not supported in C function definitions";
      case unknown_parameter_struct_tag: return "C struct parameter needs a prior visible tag declaration";
      case unknown_array_bound_parameter: return "C array bound must name an earlier parameter in this prototype";
      case unsupported_array_bound_parameter_type: return "C array bound parameter requires plain int in this subset";
      case expected_static_array_bound: return "C static array parameter requires a minimum bound";
      case expected_array_close_bracket: return "expected ']' after C array parameter bound";
      case unsupported_array_parameter_definition: return "unsupported array parameter in C function definition";
      case star_array_parameter_definition: return "C '[*]' array parameter is only allowed in a prototype";
      default: return "invalid or unsupported C function prototype";
    }
  }
  const auto& body = std::get<IntReturnBodyError>(failure);
  constexpr auto address_error = "C address-of requires a supported object lvalue";
  if (const auto* call = std::get_if<DirectIntCallProblem>(&body.problem)) {
    using enum DirectIntCallProblem;
    switch (*call) {
      case unresolved_function: return "call to an undeclared C function";
      case unsupported_pointer_to_enum_parameter:
        return "calls to C functions with a pointer to an enum parameter are unsupported";
      case unsupported_callback_prototype:
        return "C callback call currently requires an int, long long, void pointer, supported structure or discarded void result and fixed int, "
               "long long, unsigned long, integer pointer, void pointer, record pointer or supported integer structure parameters";
      case wrong_argument_count: return "incorrect number of C function arguments";
      case unsupported_address_operand: return address_error;
      case incompatible_address_argument: return "C address argument needs a matching pointer parameter";
      case discarded_pointer_qualifiers: return "C argument discards pointed-to qualifiers";
      case pointer_argument_requires_address: return "expected a C pointer, nullptr or a zero integer literal";
      case nonzero_pointer_argument: return "nonzero C integer literal does not convert implicitly to a pointer";
      case nullptr_requires_pointer: return "C nullptr argument needs a pointer parameter";
      default: return "invalid or unsupported C function call";
    }
  }
  if (const auto* problem = std::get_if<IntReturnBodyProblem>(&body.problem)) {
    using enum IntReturnBodyProblem;
    switch (*problem) {
      case unknown_local_enum_tag: return "C local declaration requires a prior visible enum tag";
      case unknown_local_union_tag: return "C local declaration requires a prior visible union tag";
      case incomplete_local_union: return "C block-scope union object requires a complete type";
      case excess_union_initializer: return "excess initializer for C union";
      case unknown_local_struct_tag: return "C local declaration requires a prior visible struct tag";
      case incomplete_local_struct: return "C automatic struct object requires a complete type";
      case local_struct_storage_limit: return "C automatic struct storage exceeds the 1 MiB function limit";
      case duplicate_local_name: return "duplicate name in the same C block";
      case self_initializer: return "reading a C object in its own initializer is unsupported";
      case missing_record_pointer_return_value: return "expected a pointer value after C return";
      case unsupported_record_pointer_return_operand:
        return "C record pointer return requires a readable named pointer, cast call, integer zero literal or nullptr";
      case undeclared_record_pointer_return_operand: return "use of an undeclared name in C record pointer return";
      case incompatible_record_pointer_return_operand: return "incompatible pointer type in C record pointer return";
      case missing_return_value: return "a return statement in a non-void C function requires a value";
      case value_in_void_return: return "a void C function cannot return a value";
      case missing_local_initializer: return "expected an initializer for this C local";
      case expected_static_array_bound:
        return "C block static array requires an explicit integer constant bound" +
               (body.detail.empty() ? std::string{} : ": " + body.detail);
      case expected_static_array_bound_close: return "expected ']' after C block static array bound";
      case nonpositive_static_array_bound: return "C block static array bound must be positive";
      case static_array_bound_too_large: return "C block static array bound exceeds the target object size limit";
      case dense_static_array_initializer_too_large: return "C block static array initializer exceeds the dense storage limit";
      case expected_static_array_initializer: return "expected a braced scalar list or compatible ordinary string for C block static array";
      case excess_local_array_initializer_elements: return excess_elements;
      case excess_static_array_initializer_elements: return "excess elements in C block static array initializer";
      case nonconstant_static_array_initializer:
        return "C block static array requires integer constant initializer elements" +
               (body.detail.empty() ? std::string{} : ": " + body.detail);
      case nonconstant_address_initializer: return "C block static address initializer: " + body.detail;
      case nonconstant_static_initializer:
        return "C block static initializer requires an integer constant expression" +
               (body.detail.empty() ? std::string{} : ": " + body.detail);
      case unsupported_local_declarator: return "unsupported C local declarator";
      case expected_array_designator_index:
        return "expected an integer constant expression in a C array designator" +
               (body.detail.empty() ? std::string{} : ": " + body.detail);
      case expected_array_designator_close: return "expected ']' after C array designator index";
      case expected_array_designator_equal: return "expected '=' after C array designator";
      case negative_array_designator: return "C array designator index must be nonnegative";
      case array_designator_out_of_bounds: return "C array designator index exceeds the last array index";
      case excess_record_initializer: return "excess initializer for C structure";
      case unsupported_local_initializer: return "unsupported C local initializer";
      case unsupported_statement: return body.detail.empty() ? "unsupported C statement" : body.detail;
      case expected_goto_label: return "expected a label name after C goto";
      case duplicate_label: return "duplicate C label in this function";
      case goto_into_vm_scope: return "C goto enters the scope of a variably modified identifier";
      case undefined_label: return "C goto target is not defined in this function";
      case unsupported_label_transfer: return "C goto into another block or across automatic declarations is not supported";
      case label_budget_exceeded: return "C label and jump analysis exceeds the supported limit";
      case body_too_large: return "C function body exceeds the syntax tree size limit";
      case unsupported_pointer_parameter: return "unsupported C pointer parameter in this function body";
      case missing_indirection_operand: return "expected an operand after C indirection operator";
      case unsupported_indirection: return "unsupported C indirection expression";
      case unmodifiable_indexed_target: return "C element update requires a modifiable indexed lvalue";
      case unmodifiable_pointer_increment: return "C pointer increment requires a modifiable pointer";
      case indirection_requires_pointer: return "C indirection requires a pointer operand";
      case expected_for_open_paren: return "expected '(' after C for";
      case expected_for_header_semicolon: return "expected ';' in C for header";
      case expected_for_close_paren: return "expected ')' after C for clauses";
      case expected_for_step_target: return "expected a named C assignment or increment/decrement target";
      case unsupported_for_step_target: return "C increment or decrement requires a supported modifiable integer or object pointer";
      case unexpected_for_step_tail: return "unexpected token after C increment or decrement";
      case expected_switch_open_paren: return "expected '(' after C switch";
      case expected_switch_close_paren: return "expected ')' after C switch expression";
      case misplaced_case: return "C case requires an enclosing switch";
      case misplaced_default: return "C default requires an enclosing switch";
      case duplicate_case: return "duplicate converted C case value";
      case duplicate_default: return "duplicate C default label";
      case expected_case_colon: return "expected ':' after C switch label";
      case unsupported_case_value:
        return "C case requires an integer constant expression" +
               (body.detail.empty() ? std::string{} : ": " + body.detail);
      case case_entry_too_large: return "C switch dispatch exceeds the function limit of 65536 bypassed automatic elements";
      case expected_do_while: return "expected while after C do body";
      case misplaced_break: return "C break requires an enclosing loop or switch";
      case misplaced_continue: return "C continue requires an enclosing loop";
      case expected_while_open_paren: return "expected '(' after C while";
      case expected_while_close_paren: return "expected ')' after C while condition";
      case statement_nesting_too_deep: return "C statement nested too deeply";
      case expected_close_brace: return "expected '}' after C block";
      case unsupported_while_assignment_target: return "C assignment requires a supported modifiable target";
      case expected_while_assignment: return "expected a C assignment operator";
      case unsupported_compound_assignment_operand:
        return "C compound assignment currently requires an ordinary integer right operand";
      case missing_comma_operand: return "expected a C expression after ','";
      case too_many_comma_operands: return "C expression exceeds 128 comma operands";
      case missing_assignment_value: return "expected a value after C assignment operator";
      default: break;
    }
  }
  if (const auto* problem = std::get_if<IntExpressionProblem>(&body.problem)) {
    if (const auto detail = generic_diagnostic(*problem); !detail.empty()) return std::string(detail);
    switch (*problem) {
      using enum IntExpressionProblem;
      case unsupported_compound_literal_context:
        return "C compound literal currently needs an evaluated operand in a supported compound statement";
      case unsupported_compound_literal_type:
        return "unsupported C compound literal type (expected unqualified int or a supported structure)";
      case incomplete_compound_literal_type:
        return "C compound literal requires a complete object type or an array of unknown size";
      case unsupported_compound_literal_storage:
        return "unsupported storage-class specifier for C compound literal";
      case unsupported_compound_literal_initializer:
        return "unsupported C compound literal initializer";
      case excess_compound_literal_initializer:
        return "excess initializer in C scalar compound literal";
      case expected_compound_literal_close_brace:
        return "expected '}' after C compound literal initializer";
      case unsupported_comparison_member_base: return "C member comparison requires a visible complete struct";
      case unsupported_comparison_member_type:
        return "unsupported C comparison for this member type or qualification";
      case unsupported_callback_member_base:
        return "C callback access requires a visible complete structure object or a pointer to one";
      case unknown_callback_member: return "no such C record member";
      case volatile_negated_pointer_member:
        return "C pointer member negation currently requires a nonvolatile pointer field";
      case unsupported_callback_member_type: return "C callback access requires a nonvolatile function pointer member";
      case unsupported_callback_null_cast:
        return "C typed callback null needs a visible unqualified function pointer typedef";
      case nonzero_callback_null_cast: return "C callback null cast currently requires a zero integer literal";
      case incomplete_pointer_arithmetic: return "C pointer arithmetic requires a complete pointed-to object type";
      case incompatible_record_pointer_types: return "C equality compares pointers to incompatible record types";
      case incompatible_callback_pointer_types: return "incompatible C function pointer types in callback comparison";
      case incomplete_structure_destination: return "C structure assignment requires a complete destination type";
      case unmodifiable_structure_destination: return "C structure assignment requires a modifiable destination";
      case unsupported_structure_return_operand:
        return "C structure return requires a compatible structure value";
      case unsupported_record_compatibility: return "comparison of these distinct C record types is not supported";
      case incompatible_structure_initializer: return "C structure initializer requires a compatible structure value";
      case unsupported_volatile_structure_initializer: return "volatile C structure copy initialization is not supported";
      case incompatible_structure_source: return "C structure assignment requires compatible structure types";
      case unsupported_volatile_structure_copy: return "volatile C structure assignment is not supported";
      case unsupported_flexible_structure_copy: return "copying a C structure with a flexible array is not supported";
      case incomplete_subscript_element: return "C subscript requires a complete object element type";
      case unsupported_scalar_member_base: return "C scalar member read requires a visible complete struct";
      case unsupported_context_member_type: return "C argument requires a supported nonvolatile pointer field";
      case context_discards_qualifiers: return "C context argument discards pointed-to qualifiers";
      case unsupported_indirect_store_member:
        return "C indirect member store supports only simple assignment through a nonvolatile pointer "
               "to a nonvolatile integer";
      case invalid_bit_field_operand: return std::string(invalid_bit_field_message);
      case unsupported_scalar_member_type:
        return "unsupported C scalar read from a member of this type or qualification";
      case unsupported_link_value_base: return "C link value requires a visible complete struct";
      case unsupported_link_value_type: return "C link value requires a nonvolatile record pointer member";
      case unsupported_member_assignment_base:
        return "C member assignment requires a supported complete record receiver";
      case expected_assignment_member: return "expected a C member name after '.' or '->'";
      case unknown_assignment_member: return "C record has no member with this name in assignment";
      case unmodifiable_assignment_member: return "C assignment requires a modifiable record member";
      case unsupported_indexed_member:
        return "C indexed member access requires a supported array or integer pointer field";
      case unsupported_assignment_member_type:
        return "unsupported C assignment to a member of this type or qualification";
      case expected_member_assignment_operator: return "unsupported C member assignment operator for this field";
      case unsupported_member_chain:
        return "C chained member assignment currently requires distinct integer fields of one structure "
               "through the same pointer and an integer literal or parameter";
      case unsupported_member_assignment_value:
        return "C pointer member assignment requires a compatible pointer or null pointer constant";
      case unsupported_callback_assignment_value:
        return "C callback conversion requires a compatible function, callback pointer or null pointer constant";
      case incompatible_callback_assignment_value:
        return "C callback conversion currently requires an exactly matching function type";
      default: break;
    }
    if (*problem == IntExpressionProblem::unsupported_address_operand) return address_error;
    if (*problem == IntExpressionProblem::invalid_void_conditional)
      return "both operands of a C conditional must have void type if either does";
    if (*problem == IntExpressionProblem::invalid_pointer_conditional)
      return "C conditional requires compatible pointers, an object and void pointer pair, "
             "or a pointer and a null pointer constant";
    if (*problem == IntExpressionProblem::invalid_boolean_pointer_compound)
      return "C += requires an arithmetic right operand for a bool destination";
    if (*problem == IntExpressionProblem::invalid_pointer_order)
      return "C relational comparison requires pointers to compatible object types";
    if (*problem == IntExpressionProblem::invalid_pointer_equality_operand)
      return "C pointer equality requires a pointer or a null pointer constant";
    if (*problem == IntExpressionProblem::invalid_update_target)
      return "C increment or decrement requires a supported modifiable integer or object pointer";
    if (*problem == IntExpressionProblem::invalid_pointer_compound)
      return "C pointer compound assignment requires += or -= with an integer offset and a complete object pointee";
    if (*problem == IntExpressionProblem::invalid_assignment_target)
      return "C assignment requires a supported modifiable scalar lvalue";
    if (*problem == IntExpressionProblem::nonzero_null_pointer_cast)
      return "unsupported C cast from a nonzero integer to a pointer";
    if (*problem == IntExpressionProblem::nonzero_pointer_assignment)
      return "nonzero C integer literal does not convert implicitly to a pointer";
    if (*problem == IntExpressionProblem::record_store_qualifiers)
      return "C record pointer first assignment requires a nonvolatile modifiable pointer to a struct";
    if (*problem == IntExpressionProblem::record_store_target)
      return "C record pointer first assignment requires an uninitialized automatic local";
    if (*problem == IntExpressionProblem::record_store_operator)
      return "C record pointer first assignment requires '='";
    if (*problem == IntExpressionProblem::unsupported_enum_call_result)
      return "C enum call requires an unqualified result compatible with int or short";
    if (*problem == IntExpressionProblem::mixed_enum_call_prototypes)
      return "mixed C enum calls require an int-compatible result and at most one int-compatible parameter";
    if (*problem == IntExpressionProblem::expected_enum_guard_equality)
      return "C enum call guard requires '==' or '!='";
    if (*problem == IntExpressionProblem::expected_guard_enumerator)
      return "C enum call guard requires a supported integer literal or visible int enumerator";
    if (*problem == IntExpressionProblem::trailing_enum_guard_operand)
      return "unexpected token after C enum call comparison";
    if (*problem == IntExpressionProblem::record_store_cast)
      return "C record pointer assignment cast requires a visible struct pointer type";
    if (*problem == IntExpressionProblem::record_member_cast_type)
      return "C record pointer member assignment cast requires the same pointer type as the field";
    if (*problem == IntExpressionProblem::record_member_cast_source)
      return "C record pointer member cast currently requires a definitely assigned local preserving pointee qualifiers";
    if (*problem == IntExpressionProblem::record_store_type)
      return "C record pointer cast requires the same pointer type as the destination";
    if (*problem == IntExpressionProblem::record_store_value)
      return "C record pointer first assignment requires a compatible pointer call";
    if (*problem == IntExpressionProblem::unsupported_pointer_assignment)
      return "C pointer assignment requires a compatible pointer or null pointer constant";
    if (*problem == IntExpressionProblem::invalid_offset_type) return "C offsetof requires a complete record type";
    if (*problem == IntExpressionProblem::unsupported_offset_index)
      return "C offsetof currently requires an in-bounds constant index into a fixed array";
    if (*problem == IntExpressionProblem::invalid_offset_member) return "expected an addressable C record member";
    if (*problem == IntExpressionProblem::expected_direct_offset) return "expected a member designator in C offsetof";
    if (*problem == IntExpressionProblem::expected_alignof_open_paren) return "expected '(' after C alignof";
    if (*problem == IntExpressionProblem::expected_alignof_close_paren) return "expected ')' after the C alignof type name";
    if (*problem == IntExpressionProblem::invalid_alignof_type) return "invalid C alignof type name";
    if (*problem == IntExpressionProblem::incomplete_alignof_type) return "C alignof requires a complete type";
    if (*problem == IntExpressionProblem::unsupported_alignof_operand) return "expected a supported C alignof type name";
    if (*problem == IntExpressionProblem::invalid_sizeof_type) return "invalid C type name in sizeof";
    if (*problem == IntExpressionProblem::incomplete_sizeof_type) return "C sizeof requires a complete object type";
    if (*problem == IntExpressionProblem::unsupported_sizeof_operand)
      return "C sizeof requires a supported complete object type with a known layout";
    if (*problem == IntExpressionProblem::unsupported_body_int_cast_type)
      return "unsupported C cast between these types";
    if (*problem == IntExpressionProblem::expected_conditional_colon)
      return "expected ':' after the middle operand of C '?:'";
    if (*problem == IntExpressionProblem::nested_too_deeply) return "C expression nested too deeply";
    return "invalid or unsupported C expression";
  }
  return "invalid or unsupported C function body";
}

}  // namespace ycxx::c23
