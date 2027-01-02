module ycxx.c23.int_return_body;

import std;
import ycxx.ast;
import ycxx.c23.builtin_specifiers;
import ycxx.c23.function_declarations;
import ycxx.c23.direct_int_call;
import ycxx.c23.direct_prototype;
import ycxx.c23.int_expression;
import ycxx.lex;
import ycxx.pp;
import ycxx.sema;
import ycxx.sema.binary_operator;
import ycxx.sema.closed_predicate;
import ycxx.sema.integer_literal;
import ycxx.stack;

namespace ycxx::c23 {

bool charge_dense_initializer(ast::u64& remaining, ast::u64 count, ast::u64 image_bytes_per_element) {
  const auto cost = 2 * sizeof(ast::ConstId) + image_bytes_per_element;
  if (!ast::array_size_fits(cost, count, remaining)) return false;
  remaining -= cost * count;
  return true;
}

bool charge_static_array(ast::Interners& in, const ast::Target& target, ast::u64& remaining,
                             ast::QualType type, ast::u64 leaf_bytes, ast::u64 slots) {
  sema::Types types(in, target);
  for (auto r = types.rec(type); r.kind == sema::TypeKind::array; r = types.rec(r.inner)) {
    if (!r.bound || !ast::array_size_fits(slots, r.bound, remaining)) return false;
    slots *= r.bound;
    if (!charge_dense_initializer(remaining, slots, types.is_array(r.inner) ? 0 : leaf_bytes)) return false;
  }
  return true;
}

bool prepare_static_row(ast::Interners& in, const ast::Target& target, ast::Compatibility compatibility,
                        std::vector<ast::ConstId>& values, ast::u32 index, ast::u64 count,
                        ast::u64& remaining, ast::QualType row, ast::u64 leaf_bytes) {
  if (index < values.size()) return true;
  const auto extent = ast::u64(index) + 1;
  if (!count) {
    const auto layout = sema::Types(in, target).fixed_scalar_placement(row);
    const auto growth = extent - values.size();
    if (!layout || !ast::array_size_fits(layout->size, extent, ast::max_array_bytes(target, compatibility)) ||
        !charge_dense_initializer(remaining, growth, 0) ||
        !charge_static_array(in, target, remaining, row, leaf_bytes, growth)) return false;
  }
  values.resize(extent, ast::ConstId::none);
  return true;
}

// N3096 §§6.3.1.3, 6.7.10. Integer fields reach this
// step after scalar conversion. Width zero never has a member or initializer ordinal.
ast::ConstId static_member_value(ast::Interners& in, const ast::Target& target,
                                 const sema::FieldRec& field, ast::ConstId value) {
  if (!field.bit_width) return value;
  const auto type = in.canonical(field.type);
  const bool sign = ast::is_signed(target, *ast::builtin_of(in, type));
  return ast::int_value(in, target, type, ast::wrap(ast::int_bits(in, value), field.bit_width, sign));
}

ast::ConstId static_scalar_zero(ast::Interners& in, const ast::Target& target, ast::QualType type) {
  type = ast::without_cv(type);
  if (!ast::is_pointer(in, type)) return ast::int_value(in, target, type, 0);
  sema::Types types(in, target);
  return sema::Values(in, types).null_pointer(type);
}

ast::ConstId complete_static_array(ast::Interners& in, const ast::Target& target, ast::QualType type,
                                           std::vector<ast::ConstId>& elements) {
  // VAggregate contains every element. The array retains its qualifiers,
  // while individual values have the unqualified element type.
  sema::Types types(in, target);
  const auto array = types.rec(type);
  if (elements.size() < array.bound || std::ranges::contains(elements, ast::ConstId::none)) {
    // N3096 §6.7.10. Reuse one typed zero row for all missing rows.
    // The checked fixed rank bounds recursion even for unit extents.
    std::vector<ast::ConstId> empty;
    const auto zero = types.is_array(array.inner) ? complete_static_array(in, target, array.inner, empty)
                                                  : static_scalar_zero(in, target, array.inner);
    std::ranges::replace(elements, ast::ConstId::none, zero);
    elements.resize(array.bound, zero);
  }
  return sema::Values(in, types).aggregate(type, elements);
}

ast::ConstId static_string_array(ast::Interners& in, const ast::Target& target, ast::QualType type,
                                 std::span<const ast::u32> units) {
  // N3096 §§6.4.5, 6.7.10. Named storage is independent of the string
  // object. Completion supplies the terminator (if any) and padding.
  sema::Types types(in, target);
  sema::Values values(in, types);
  const auto element = ast::without_cv(types.rec(type).inner);
  std::vector<ast::ConstId> bytes;
  bytes.reserve(types.rec(type).bound);
  for (auto unit : units) bytes.push_back(values.integer(element, unit));
  return complete_static_array(in, target, type, bytes);
}

// N3096 §§6.6, 6.7.6.2, 6.7.10, 6.8.4.2. A case converts to the
// promoted switch type. Bounds and designators retain the original
// integer type until range checking. None adds runtime evaluation.
static std::expected<ast::ConstId, IntReturnBodyError> integer_prefix(
    ast::Interners& in, const ast::Target& target, const pp::Region& region, ast::ItemId item,
    ast::u32& pos, ast::u32 end, std::optional<ResolveIntLocal> resolve, const IntCallContext& scope,
    IntReturnBodyProblem problem, IntReturnBodyProblem missing_delimiter,
    std::optional<ast::QualType> destination = std::nullopt) {
  using enum lex::Tk;
  const auto start = pos;
  // Bound the draft even for an extremely wide file-scope expression.
  end = start + std::min(end - start, ast::max_node_index / 8);
  std::pmr::monotonic_buffer_resource scratch;
  ast::Builder drafts(in, &scratch);
  const auto expression = analyze_int_expression(in, drafts, target, region, start, end, resolve,
                                                  &scope, ExpressionUse::constant_prefix);
  if (!expression) {
    const auto error = expression.error();
    const auto token = error.token < end ? region.tokens[error.token].kind : eof;
    if (error.problem == IntExpressionProblem::nested_too_deeply || token == int_lit || token == char_lit)
      return std::unexpected(IntReturnBodyError{error.token, error.problem});
    return std::unexpected(IntReturnBodyError{error.token, problem});
  }
  pos += drafts.width(expression->node);
  if (pos >= end || region.tokens[pos].kind != (destination ? colon : r_square))
    return std::unexpected(IntReturnBodyError{pos, missing_delimiter});
  auto value = integer_constant_value(in, target, scope.compatibility, drafts, *expression,
                                      destination.value_or(expression->type), {item, start});
  if (!value)
    return std::unexpected(IntReturnBodyError{value.error().where.offset, problem, std::move(value.error().message)});
  return *value;
}

std::expected<ArrayDesignator, IntReturnBodyError> array_designator(
    ast::Interners& in, const ast::Target& target, const pp::Region& region, ast::ItemId item,
    ast::u32& pos, ast::u32 end, std::optional<ResolveIntLocal> resolve, const IntCallContext& scope,
    ast::u64 count, ast::u64 limit, lex::Tk continuation, IntReturnBodyProblem too_large) {
  using enum IntReturnBodyProblem;
  const auto at = ++pos;
  const auto index = integer_prefix(in, target, region, item, pos, end, resolve, scope,
                                    expected_array_designator_index, expected_array_designator_close);
  if (!index) return std::unexpected(index.error());
  const auto& integer = in.values.get<ast::VInt>(*index);
  const auto bits = integer.bits;
  if (ast::is_signed(target, *ast::builtin_of(in, integer.type)) && ast::is_negative(bits))
    return std::unexpected(IntReturnBodyError{at, negative_array_designator});
  if (count && (bits.hi || bits.lo >= count))
    return std::unexpected(IntReturnBodyError{at, array_designator_out_of_bounds});
  if (bits.hi || bits.lo >= limit || bits.lo >= std::numeric_limits<ast::u32>::max())
    return std::unexpected(IntReturnBodyError{at, too_large});
  ++pos;
  if (continuation != lex::Tk::eof && pos < end && region.tokens[pos].kind == continuation)
    return ArrayDesignator{ast::u32(bits.lo), true};
  if (pos >= end || region.tokens[pos].kind != lex::Tk::equal)
    return std::unexpected(IntReturnBodyError{pos, expected_array_designator_equal});
  ++pos;
  return ArrayDesignator{ast::u32(bits.lo), false};
}

std::vector<ast::ConstId> initial_row_values(ast::Interners& in, bool braced, ast::ConstId prior) {
  if (braced || prior == ast::ConstId::none) return {};
  const auto values = in.seqs.elements(in.values.get<ast::VAggregate>(prior).elems);
  return {values.begin(), values.end()};
}

bool prepare_static_element(std::vector<ast::ConstId>& values, ast::u32 index, ast::u64 count,
                            ast::u64& remaining, ast::u64 bytes) {
  if (index < values.size()) return true;
  const auto extent = ast::u64(index) + 1;
  if (!count && !charge_dense_initializer(remaining, extent - values.size(), bytes)) return false;
  values.resize(extent, ast::ConstId::none);
  return true;
}

std::expected<ast::BodySema, IntReturnBodyError> analyze_int_return_body(
    ast::Interners& in, const ast::Target& target, const DirectPrototype& prototype,
    const pp::Region& region, ast::u32 begin, ast::u32 end, std::pmr::memory_resource* arena,
    LookupReturnFunction file_function, std::optional<NoteFunctionUse> note_function_use,
    std::optional<LookupTypedef> lookup_typedef, bool hosted_main, std::optional<LookupIntObject> lookup_object,
    std::optional<StaticLocalContext> statics, std::optional<LookupStructMember> lookup_member,
    std::optional<LookupIntEnumerator> file_enumerator, std::optional<ast::QualType> va_list_parameter,
    std::optional<LookupLocalTypes> local_types, std::optional<LookupEnumInteger> lookup_enum_integer,
    std::optional<LookupEnumCall> enum_call) {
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
  // omitted elements. Bound expanded edges separately across the body.
  constexpr u32 max_array_elements = 4096;
  constexpr auto max_body_tokens = ast::max_node_index / 8;
  if (tokens.size() > max_body_tokens) return failure(body_too_large, max_body_tokens);
  const auto function_type = in.canonical(prototype.function_type);
  if (!in.types.is<ast::TFunction>(function_type)) return failure(unsupported_function_type, 0);
  const auto function = in.types.get<ast::TFunction>(function_type);
  const auto params = in.seqs.elements(function.params);
  const bool returns_void = ast::is_void(in, function.ret);
  // N3096 §6.9.1. Query the declared representation independently
  // of the forms admitted for local declarations in this body.
  const auto& representation = local_types && local_types->object_integer
      ? local_types->object_integer : lookup_enum_integer;
  // N3096 §§6.2.4, 6.7.2.2. Keep the nominal type in the slot
  // and admit the same scalar representations as direct results.
  const auto scalar_enum = [&](ast::QualType type) {
    if (!representation || !in.types.is<ast::TEnum>(type)) return false;
    const auto integer = (*representation)(ast::without_cv(type));
    return integer == ast::builtin(in, ast::Builtin::short_) ||
           integer == ast::builtin(in, ast::Builtin::int_) ||
           integer == ast::builtin(in, ast::Builtin::unsigned_int);
  };
  const bool returns_enum = scalar_enum(function.ret);
  // N3096 §§6.7.6.3, 6.8.6.4. A validated callback result is
  // an ordinary pointer value. Its pointee is never invoked by return.
  const bool returns_callback = ast::is_pointer(in, function.ret) && ast::cv_of(function.ret) == ast::Cv::none &&
                                ast::is_function(in, ast::pointee_of(in, function.ret));
  const bool returns_record_pointer = record_pointer(in, function.ret);
  const bool returns_record = in.types.is<ast::TClass>(function.ret) && lookup_member &&
      admitted_record_parameter(in, function, function.ret, lookup_member->complete_record(function.ret, true));
  if (function.linkage != ast::LangLinkage::c || function.variadic ||
      params.size() != prototype.parameters.size() ||
      (!returns_void && !returns_record_pointer && !returns_record && !returns_enum && !returns_callback &&
       !admitted_integer_value(in, ast::without_cv(function.ret)) &&
       !admitted_call_pointer(in, function.ret)))
    return failure(unsupported_function_type, 0);
  std::vector<ast::LocalRec> locals;
  locals.reserve(params.size());
  // Keep the ordered ABI slots independent of the
  // lookup index so reads and redeclarations need no scan of earlier declarations.
  // Block typedefs and enumerators occupy the ordinary namespace
  // without consuming runtime slots. Compare their declaration sites.
  struct Binding {
    u32 at;
    std::variant<u32, ast::QualType, ast::DeclRef, IntEnumerator, const ast::DeclSema*, std::monostate> value;
  };
  std::unordered_map<ast::NameId, Binding> slots;
  slots.reserve(params.size());
  // Parameter objects retain top-level const even though the function
  // type and the result of an lvalue conversion omit it (N3096 §§6.3.2.1/2,
  // 6.7.6.3/14, N3220 §§6.3.2.1/2, 6.7.7.4/14). Stores check the slot type.
  for (const auto& param : prototype.parameters) {
    const auto type = in.canonical(param.object_type);
    const bool record_parameter = param.name &&
        ((returns_enum && record_pointer(in, type)) ||
         ((returns_record_pointer || admits_record_forwarding(in, function.ret)) &&
          (record_pointer(in, type) || record_double_pointer(in, type)))) &&
        sema::Sema::cv_within(ast::cv_of(type), ast::Cv::const_);
    // N3096 §§6.7.6.3, 6.9.1. A named callback is a pointer object.
    // Its signature was checked with the prototype. Preserve the slot's cv.
    const bool callback_parameter = param.name &&
        (returns_void || returns_enum || returns_callback || returns_record ||
         admitted_callback_integer(in, ast::without_cv(function.ret))) &&
        ast::is_pointer(in, type) && ast::is_function(in, ast::pointee_of(in, type)) &&
        sema::Sema::cv_within(ast::cv_of(type), ast::Cv::const_);
    const bool record_value = in.types.is<ast::TClass>(type) && lookup_member &&
        admitted_record_parameter(in, function, type, lookup_member->complete_record(type, true));
    // N3096 §§6.7.6.3, 6.9.1. Keep the nominal type on the incoming
    // object. The ordinary enum operand path handles value conversion.
    const bool enum_value = in.types.is<ast::TEnum>(type) && representation &&
        sema::Sema::cv_within(ast::cv_of(type), ast::Cv::const_) &&
        (*representation)(ast::without_cv(type)).has_value();
    if (!record_parameter && !record_value && !callback_parameter && !enum_value && !admitted_scalar_object(in, type)) {
      const auto problem = ast::is_pointer(in, type) ? unsupported_pointer_parameter : unsupported_parameter_type;
      return std::unexpected(IntReturnBodyError{param.begin, problem});
    }
    // N3096 §6.9.1. An unnamed parameter still occupies its shared IR
    // argument slot. As in C++ and ParamSema, its spelling is empty.
    const auto spelling = param.name ? region.name(region.tokens[*param.name]) : std::string_view{};
    const auto name = in.names.intern(spelling);
    if (param.name) slots.emplace(name, Binding{0, u32(locals.size())});
    locals.push_back({name, type, ast::EntityId::none, ast::NodeId::none, sema::local_flag::parameter});
  }

  ast::Builder builder(in, arena);
  const auto name_at = [&](u32 offset) {
    return in.names.intern(region.name(tokens[offset]));
  };
  // Clang's GNU C spelling preserves each written typedef, even when
  // two names denote the same canonical type. Inspect the declaration
  // ranges already validated by the prototype parser. Never recursively
  // expand aliases or reconstruct a pointer typedef from its pointee.
  const auto signature = [&](std::string& text, std::string_view name) {
    const auto definition = *statics->definition;
    sema::Types types(in, target);
    constexpr std::size_t limit = 65536;
    const auto append = [&](std::string_view piece) {
      if (piece.size() > limit - text.size()) return false;
      text += piece;
      return true;
    };
    const auto component = [&](ast::QualType type, u32 first, u32 last, bool adjusted) {
      if (first > last || last > region.tokens.size()) return false;
      std::optional<u32> written;
      std::string_view tag;
      bool qualified = false;
      unsigned stars = 0;
      for (auto i = first; i < last; ++i) {
        const auto token = region.tokens[i].kind;
        if (token == identifier) {
          if (written) return false;
          written = i;
        } else if (token == kw_struct) tag = "struct ";
        else if (token == kw_enum) tag = "enum ";
        else if (token == kw_const && !stars) qualified = true;
        else if (token == star) ++stars;
        else if (token == l_paren || token == kw_volatile || token == kw_restrict ||
                 (token == kw_const && stars)) return false;
      }
      if (written) {
        if (adjusted) ++stars;
        if (qualified && !append("const ")) return false;
        if (!append(tag)) return false;
        if (!append(region.name(region.tokens[*written]))) return false;
        if (stars && !append(" ")) return false;
        while (stars) {
          if (!append("*")) return false;
          --stars;
        }
        return true;
      }
      auto leaf = in.canonical(type);
      while (ast::is_pointer(in, leaf)) leaf = ast::pointee_of(in, leaf);
      if (!ast::builtin_of(in, leaf)) return false;
      return append(types.spell(type));
    };
    if (!component(function.ret, definition.begin, definition.name, false)) return false;
    if (!text.ends_with("*") && !append(" ")) return false;
    if (!append(name) || !append("(")) return false;
    if (params.empty() && !append("void")) return false;
    for (const auto& param : prototype.parameters) {
      if (&param != &prototype.parameters.front() && !append(", ")) return false;
      if (param.callback || !param.restrict_tokens.empty() ||
          !component(param.object_type, param.begin, param.name.value_or(param.end), param.array.has_value()))
        return false;
    }
    return append(")");
  };
  // N3096 §6.4.2.2. Bind each used predefined identifier as if a
  // static const char array were declared just inside the opening brace.
  // The TU owns its storage. Neither a macro nor a pooled string literal
  // can model that identity across calls and translation units.
  std::vector<ast::Child> predefined;
  if (statics && statics->definition && statics->definition->name < begin) {
    for (u32 at = 1; at < tokens.size(); ++at) {
      if (kind(at) != identifier) continue;
      const auto spelling = region.name(tokens[at]);
      const bool pretty = spelling == "__PRETTY_FUNCTION__";
      if (!pretty && spelling != "__func__") continue;
      const auto local = name_at(at);
      if (slots.contains(local)) continue;
      const auto name = region.name(region.tokens[statics->definition->name]);
      std::string text;
      if (pretty && statics->compatibility == ast::Compatibility::clang) {
        if (!signature(text, name)) return failure(unsupported_function_type, at);
      } else {
        if (name.size() >= statics->remaining_table_bytes)
          return failure(dense_static_array_initializer_too_large, at);
        text = name;
      }
      sema::Types types(in, target);
      const auto extent = text.size() + 1;
      if (extent > ast::max_array_bytes(target, statics->compatibility) ||
          !charge_dense_initializer(statics->remaining_table_bytes, extent, 1))
        return failure(dense_static_array_initializer_too_large, at);
      const auto type = types.array(ast::builtin(in, ast::Builtin::char_, ast::Cv::const_), extent);
      std::vector<u32> units;
      units.reserve(text.size());
      for (unsigned char c : text) units.push_back(c);
      const auto initial = static_string_array(in, target, type, units);
      const auto index = u32(locals.size());
      const auto entity = statics->bind(local, type, index, begin + at);
      const auto node = builder.add(ast::StaticVar{index, {}, initial, ast::EntityId::none, false}, 1);
      locals.push_back({local, type, entity, node, 0});
      slots.emplace(local, Binding{at, index});
      predefined.push_back({node, at});
    }
  }
  const auto binding = [&](ast::NameId name) -> std::optional<Binding> {
    const auto slot = slots.find(name);
    if (slot == slots.end()) return std::nullopt;
    return slot->second;
  };
  // A block prototype remains callable, but like every ordinary binding
  // it masks file enumerators even in constant expressions (N3096 §§6.2.1, 6.2.3).
  const auto visible_file_enumerator = [&](ast::NameId name, u32 use) -> std::optional<IntEnumerator> {
    if (slots.contains(name)) return std::nullopt;
    return (*file_enumerator)(name, use);
  };
  std::optional<LookupIntEnumerator> lookup_enumerator;
  if (file_enumerator) lookup_enumerator.emplace(visible_file_enumerator);
  const auto block_enumerator = [&](ast::NameId name, u32 use) -> std::optional<IntEnumerator> {
    if (const auto current = binding(name)) {
      if (const auto* value = std::get_if<IntEnumerator>(&current->value)) {
        local_types->note_enumerator(use, begin + current->at);
        return *value;
      }
    }
    return std::nullopt;
  };
  // A block prototype names a linked function without publishing its
  // name in the enclosing scope (N3096 §§6.2.1, 6.2.2).
  const auto lookup = [&](ast::NameId name) -> const ast::DeclSema* {
    if (const auto current = binding(name)) {
      if (const auto* decl = std::get_if<const ast::DeclSema*>(&current->value)) return *decl;
      return nullptr;
    }
    return file_function(name);
  };
  const auto find_local = [&](ast::NameId name) -> std::optional<u32> {
    if (const auto current = binding(name))
      if (const auto* index = std::get_if<u32>(&current->value)) return *index;
    return std::nullopt;
  };
  const auto hides_file_object = [&](ast::NameId name) {
    const auto current = binding(name);
    return current && !std::holds_alternative<ast::DeclRef>(current->value);
  };
  const auto resolve = [&](ast::NameId operand) -> std::expected<u32, IntExpressionProblem> {
    if (const auto index = find_local(operand)) {
      const auto type = locals[*index].type;
      if (admitted_integer_value(in, ast::without_cv(type)) || admitted_local_pointer(in, type) ||
          in.types.is<ast::TEnum>(type)) return *index;
      return std::unexpected(IntExpressionProblem::unsupported_identifier_operand);
    }
    // Defer a constant to the expression reader's typed literal path.
    if (const auto current = binding(operand); current && std::holds_alternative<IntEnumerator>(current->value))
      return std::unexpected(IntExpressionProblem::unresolved_identifier);
    if (hides_file_object(operand) || lookup(operand))
      return std::unexpected(IntExpressionProblem::unsupported_identifier_operand);
    return std::unexpected(IntExpressionProblem::unresolved_identifier);
  };
  const auto visible_linked_object = [&](ast::NameId name) -> std::optional<ast::DeclRef> {
    if (const auto current = binding(name)) {
      if (const auto* object = std::get_if<ast::DeclRef>(&current->value)) return *object;
      return std::nullopt;
    }
    return lookup_object ? (*lookup_object)(name) : std::nullopt;
  };
  const auto file_object = [&](ast::NameId name) { return visible_linked_object(name).has_value(); };
  const auto hidden = [&](ast::NameId name) {
    if (const auto current = binding(name)) return !std::holds_alternative<const ast::DeclSema*>(current->value);
    return file_object(name);
  };
  const auto visible_typedef = [&](u32 token) -> std::optional<ast::QualType> {
    // Parameters and in-scope locals hide file-scope typedefs, including
    // within their own initializers (both drafts §§6.2.1/4,7, 6.2.3/1).
    const auto name = name_at(token - begin);
    if (const auto current = binding(name)) {
      if (const auto* type = std::get_if<ast::QualType>(&current->value)) return *type;
      return std::nullopt;
    }
    if (!lookup_typedef || file_object(name)) return std::nullopt;
    return (*lookup_typedef)(token);
  };
  // A local alias can shadow a file typedef of the same spelling and
  // type. Keep the ordinary binding's source site for navigation.
  const auto named_record = [&](u32 token, std::optional<ast::QualType> alias) -> std::optional<LocalStructBinding> {
    if (!local_types) return std::nullopt;
    std::optional<u32> declaration;
    if (alias)
      if (const auto prior = binding(name_at(token - begin))) declaration = begin + prior->at;
    return local_types->named(token, alias, declaration);
  };
  // sizeof, alignof and offsetof fold away the operand. Record its
  // lexical declaration first, including a same-type shadow.
  const auto outer_members = lookup_member;
  const auto block_layout = [&](u32 token, std::optional<ast::QualType> alias) {
    if (alias) {
      if (const auto current = binding(name_at(token - begin));
          current && std::holds_alternative<ast::QualType>(current->value)) {
        local_types->note_designator(token, begin + current->at);
        return alias;
      }
    }
    return outer_members->layout_type(token, alias);
  };
  if (lookup_member && local_types)
    lookup_member->layout_type = decltype(lookup_member->layout_type){block_layout};
  const auto lookup_tag = [&](u32 token) -> std::optional<ast::QualType> {
    const auto tag = named_record(token, std::nullopt);
    if (!tag) return std::nullopt;
    return tag->type;
  };
  const auto callback_object = [&](ast::QualType type) {
    return ast::is_pointer(in, type) && ast::is_function(in, ast::pointee_of(in, type));
  };
  const auto evaluate_static = [&](std::optional<ast::QualType> destination, u32 first, u32 end) {
    // N3096 §§6.2.1/7, 6.2.4, 6.6. Only a completed block static
    // has a storage entity here. Other local bindings still hide outer
    // objects. A block extern retains its linked object.
    const auto visible_object = [&](ast::NameId name) -> std::optional<ast::DeclRef> {
      if (const auto index = find_local(name)) {
        const auto& local = locals[*index];
        if (local.entity == ast::EntityId::none) return std::nullopt;
        return ast::DeclRef{{in.canonical(local.type), ast::ValueCategory::lvalue, 0}, local.entity};
      }
      return visible_linked_object(name);
    };
    IntCallContext scope{.lookup_typedef = visible_typedef, .lookup_object = visible_object,
                         .compatibility = statics->compatibility, .warn = statics->warn};
    // N3096 §§6.5.3.4, 6.6. Even an address offset may use sizeof
    // on a local. No runtime resolver is supplied for evaluated reads.
    // N3096 §§6.2.1, 6.6, 6.7.10. The same ordinary bindings hide
    // enumerators in a block constant expression as in a runtime read.
    scope.lookup_member = lookup_member;
    scope.lookup_tag = lookup_tag;
    scope.lookup_enum_integer = lookup_enum_integer;
    if (local_types) scope.object_integer = local_types->object_integer;
    if (local_types) scope.enum_tag = local_types->enum_tag;
    scope.lookup.emplace(lookup);
    // N3096 §§6.6, 6.9. Taking a function address for a local
    // static refers to the same entity as a file-scope initializer.
    if (destination && callback_object(*destination)) scope.note_use = note_function_use;
    scope.hidden.emplace(hidden);
    if (lookup_enumerator) scope.lookup_enumerator.emplace(*lookup_enumerator);
    scope.block_enumerator.emplace(block_enumerator);
    scope.locals = locals;
    scope.find_slot = find_local;
    return statics->evaluate(destination, begin + first, begin + end, scope);
  };
  // A declaration may relocate locals. Borrow the current span only for
  // the duration of one expression.
  // N3096 §§6.2.1, 6.7.10. Scalar initializers and returns
  // resolve names before conversion to the destination type.
  const bool int_body = ast::without_cv(function.ret) == ast::builtin(in, ast::Builtin::int_);
  // N3096 §§6.2.1, 6.6, 6.7.10. A designator index uses the
  // same visible enumerators as an array bound or initializer.
  const auto call_context = [&]() {
    IntCallContext calls{lookup, note_function_use, locals, hidden, find_local,
                          LookupTypedef{visible_typedef}, LookupIntObject{visible_linked_object}, std::nullopt,
                          statics ? statics->compatibility : ast::Compatibility::spec,
                          statics ? statics->warn : std::nullopt, lookup_member, lookup_enumerator,
                          false, va_list_parameter, lookup_enum_integer, lookup_tag,
                          local_types ? std::optional{local_types->enum_tag} : std::nullopt};
    if (local_types) calls.object_integer = local_types->object_integer;
    calls.block_enumerator.emplace(block_enumerator);
    return calls;
  };
  const auto expression_error = [](IntExpressionError error) {
    if (error.call) return IntReturnBodyError{error.token, *error.call, {}, error.prior_token, error.callee_token};
    return IntReturnBodyError{error.token, error.problem, {}, error.prior_token};
  };
  // The parameter names share the outer block. Each inner block records only
  // the bindings it shadows. Slot identities survive scope exit in BodySema.
  struct Scope {
    u32 first;
    bool nested;
    std::vector<std::pair<ast::NameId, std::optional<Binding>>> previous;
    bool switch_entry;
    u32 automatic_elements = 0;
    u32 first_local = 0;
    std::vector<ast::Child>* literal_storage = nullptr;
  };
  // A block token identifies its scope even among siblings. Its last
  // automatic slot uniquely identifies the prefix of declarations in it.
  struct JumpScope {
    u32 block;
    u32 last_object = 0;
    u32 last_vm = 0;
  };
  using JumpPath = std::vector<JumpScope>;
  std::optional<u32> unsupported_vm_bound;
  JumpPath path;
  u32 active_elements = 0;
  // Each direct entry emits fresh storage for each crossed local.
  // Charge arrays by their scalar count to bound both frame and IR
  // growth across all dispatch edges, including nested switches.
  u32 remaining_bypasses = 65536;
  const auto restore_bindings = [&](const auto& saved) {
    for (const auto& [name, previous] : saved) {
      if (previous) slots.at(name) = *previous;
      else slots.erase(name);
    }
  };
  const auto leave_scope = [&](const Scope& scope) {
    path.pop_back();
    active_elements -= scope.automatic_elements;
    restore_bindings(scope.previous);
    if (local_types) local_types->restore_tags(begin + scope.first);
  };
  const auto object_alias = [&](u32 offset) -> std::optional<ast::QualType> {
    const auto alias = visible_typedef(begin + offset);
    if (!alias) return std::nullopt;
    const auto type = in.canonical(*alias);
    if (!admitted_scalar_object(in, type) && !callback_object(type) &&
        !ast::is_array(in, type) && !in.types.is<ast::TEnum>(type))
      return std::nullopt;
    return alias;
  };
  const auto record_alias = [&](u32 at) -> std::optional<ast::QualType> {
    if (kind(at) != identifier) return std::nullopt;
    const auto alias = visible_typedef(begin + at);
    if (!alias || !in.types.is<ast::TClass>(in.canonical(*alias))) return std::nullopt;
    return alias;
  };
  const auto identifier_label = [&](u32 at) { return kind(at) == identifier && kind(at + 1) == colon; };
  const auto starts_declaration = [&](u32 at) {
    if (identifier_label(at)) return false;
    if (kind(at) == kw_volatile) {
      while (kind(at) == kw_const || kind(at) == kw_volatile) ++at;
      return kind(at) == kw_struct || kind(at) == kw_union || record_alias(at) || kind(at) == kw_int ||
             kind(at) == kw_char || kind(at) == kw_short || kind(at) == kw_long ||
             kind(at) == kw_bool || kind(at) == kw_unsigned || kind(at) == kw_signed;
    }
    return kind(at) == kw_struct || kind(at) == kw_union || kind(at) == kw_enum || kind(at) == kw_typedef ||
           (kind(at) == kw_static_assert && local_types) ||
           kind(at) == kw_extern || (statics && kind(at) == kw_static) ||
           kind(at) == kw_int || kind(at) == kw_long || kind(at) == kw_double ||
           kind(at) == kw_signed || kind(at) == kw_unsigned || kind(at) == kw_char || kind(at) == kw_short ||
           kind(at) == kw_bool || kind(at) == kw_const || kind(at) == kw_void ||
           (kind(at) == identifier && (object_alias(at) || record_alias(at)));
  };
  // The array element budget does not account for arrays inside a
  // record. Bound aligned storage for all automatic records together.
  constexpr ast::u64 record_limit = 1024 * 1024;
  ast::u64 record_bytes = 0;
  const auto charge_records = [&](const LocalStructBinding& record, ast::u64 count) {
    const auto offset = record_bytes % record.align;
    const auto padding = offset ? record.align - offset : 0;
    const auto remaining = record_limit - record_bytes;
    if (padding > remaining || !ast::array_size_fits(record.size, count, remaining - padding)) return false;
    record_bytes += padding + record.size * count;
    return true;
  };
  u32 remaining_elements = max_array_elements;
  // Replacing a row leaves its old edges in the draft builder.
  u32 remaining_replaced_elements = max_array_elements;
  // Charge decoded string bytes and implicit rows without brace tokens
  // separately from the per-token allowance.
  auto remaining_expansion_nodes = ast::max_node_index - 8 * tokens.size();
  struct Initializer {
    ast::QualType type;
    ast::NodeId node = ast::NodeId::none;
    u32 at = 0;
    ast::ConstId constant = ast::ConstId::none;
  };
  const auto constant_prefix = [&](u32& pos, const IntCallContext& calls, IntReturnBodyProblem problem,
                                   IntReturnBodyProblem missing_delimiter,
                                   std::optional<ast::QualType> destination = std::nullopt)
      -> std::expected<ast::ConstId, IntReturnBodyError> {
    auto absolute = begin + pos;
    const auto item = statics ? statics->source_item : ast::ItemId{};
    auto result = integer_prefix(in, target, region, item, absolute, end, ResolveIntLocal{resolve},
                                 calls, problem, missing_delimiter, destination);
    pos = absolute - begin;
    return result;
  };
  // N3096 §§6.7.6.2, 6.7.8. Fixed block typedefs and automatic
  // objects share extent checks. Only an object consumes storage.
  const auto block_extent = [&](u32& pos, ast::u64 bytes) -> std::expected<ast::u64, IntReturnBodyError> {
    const auto at = pos;
    const auto bound = constant_prefix(pos, call_context(), unsupported_local_declarator,
                                       unsupported_local_declarator);
    if (!bound) return std::unexpected(bound.error());
    const auto mode = statics ? statics->compatibility : ast::Compatibility::spec;
    const auto size = fixed_array_count(in, target, mode, *bound, bytes);
    if (!size) return failure(unsupported_local_declarator, at);
    return *size;
  };
  // N3096 §§6.2.1/7, 6.7.6.2. Check dimensions in source order
  // before binding the name, then form array types from the inside out.
  // Only materialized arrays draw on the automatic element budget.
  const auto fixed_rows = [&](ast::QualType element, u32& pos, ast::u64 bytes, u32 rank,
                              u32* materialized = nullptr) -> std::expected<ast::QualType, IntReturnBodyError> {
    std::vector<ast::u64> extents;
    // Pointer slots are supported only in one-dimensional arrays.
    const auto limit = ast::is_pointer(in, element) ? 1u : max_fixed_array_rank;
    while (kind(pos) == l_square) {
      if (rank++ >= limit) return failure(unsupported_local_declarator, pos);
      const auto at = ++pos;
      const auto size = block_extent(pos, bytes);
      if (!size) return std::unexpected(size.error());
      if (materialized) {
        if (*size > remaining_elements / *materialized) return failure(unsupported_local_declarator, at);
        *materialized *= u32(*size);
      }
      bytes *= *size;
      extents.push_back(*size);
      ++pos;
    }
    sema::Types types(in, target);
    for (auto extent : extents | std::views::reverse) element = types.array(element, extent);
    return element;
  };
  const auto static_initializer = [&](ast::QualType type, ScalarInitializerRange range)
      -> std::expected<ast::ConstId, IntReturnBodyError> {
    if (range.empty_braces()) return static_scalar_zero(in, target, type);
    return evaluate_static(type, range.begin, range.end);
  };
  const auto empty_initializer = [&](ast::QualType type, u32 open) {
    const ast::ExprInfo info{ast::without_cv(type), ast::ValueCategory::prvalue, 0};
    return Initializer{type, builder.add(ast::ValueInit{info}, 2), open};
  };
  std::vector<PointerStore> written_pointers;
  u32 last_named_label = 0;
  std::optional<bool> has_goto;
  const auto assigned_slot = [&](u32 slot) {
    // A goto to an intervening label could bypass even a top-level store.
    return slot < written_pointers.size() &&
           written_pointers[slot].unconditional_at > last_named_label;
  };
  const auto automatic_initializer = [&](ast::NameId name, ast::QualType type, ScalarInitializerRange range,
                                         LiteralStorage* literals = nullptr, bool assigned_reads = false)
      -> std::expected<Initializer, IntReturnBodyError> {
    if (range.empty_braces()) return empty_initializer(type, range.begin - 1);
    const auto init = range.begin;
    const auto pos = range.end;
    bool self = false;
    const auto read = [&](ast::NameId operand) -> std::expected<u32, IntExpressionProblem> {
      if (operand == name) {
        self = true;
        return std::unexpected(IntExpressionProblem::unsupported_identifier_operand);
      }
      return resolve(operand);
    };
    // N3096 §§6.2.1/7, 6.3.1.3, 6.7.10/12. Resolve a visible
    // enumerator at its own type before the assignment conversion.
    auto calls = call_context();
    if (assigned_reads) calls.assigned_slot.emplace(assigned_slot);
    if (enum_call && (in.types.is<ast::TEnum>(type) || ast::without_cv(type) == ast::builtin(in, ast::Builtin::int_)))
      calls.enum_call.emplace(*enum_call);
    calls.pending_literals = literals;
    calls.destination = type;
    const auto value = analyze_int_expression(in, builder, target, region, begin + init, begin + pos,
                                              ResolveIntLocal{read}, &calls);
    if (!value) {
      const auto error = value.error();
      if (self) return failure(self_initializer, error.token - begin);
      if (!error.call && (error.problem == IntExpressionProblem::unsupported_pointer_assignment ||
                          error.problem == IntExpressionProblem::unresolved_identifier ||
                          error.problem == IntExpressionProblem::unsupported_identifier_operand))
        return failure(unsupported_local_initializer, error.token - begin);
      return std::unexpected(expression_error(error));
    }
    // Each initializer is a full expression, converted as for assignment
    // (N3096 §§6.7.10/12, 6.8/3–5). The shared LocalVar runs on every entry.
    return Initializer{type, value->node, init};
  };
  // N3096 §§6.5.16.1, 6.7.10. A complete compatible record
  // expression consumes a whole subobject before brace elision.
  // Use ordinary initialization for the type check and lvalue read.
  const auto record_operand_at = [&](u32 at, const LocalStructBinding& destination) {
    // N3096 §6.7.10. An incompatible record can still initialize
    // the first subaggregate through elided braces. Descend only on
    // a known mismatch, never on an unsupported compatibility check.
    const auto whole = [&](ast::QualType source) {
      source = ast::without_cv(in.canonical(source));
      if (!in.types.is<ast::TClass>(source)) return false;
      if (source == ast::without_cv(in.canonical(destination.type)) || destination.members.empty() ||
          !in.types.is<ast::TClass>(in.canonical(destination.members.front().type))) return true;
      return !lookup_member || lookup_member->compare(source, destination.type) != RecordMatch::different;
    };
    const bool dereference = kind(at) == star;
    at += dereference;
    if (kind(at) != identifier) return false;
    const auto name = name_at(at);
    if (kind(at + 1) == l_paren && !dereference && !hidden(name)) {
      const auto* decl = lookup(name);
      if (!decl || !ast::is_function(in, decl->type)) return false;
      return whole(in.types.get<ast::TFunction>(in.canonical(decl->type)).ret);
    }
    const auto delimiter = at + 1 + (dereference && (kind(at + 1) == plusplus || kind(at + 1) == minusminus));
    if (kind(delimiter) != comma && kind(delimiter) != r_brace) return false;
    const auto index = find_local(name);
    if (!index) {
      // N3096 §6.7.10 example 12. A linked record source consumes
      // the entire child. The ordinary copy path checks compatibility
      // before any later designator can replace a field.
      if (dereference) return false;
      const auto object = visible_linked_object(name);
      return object && whole(object->info.type);
    }
    auto type = in.canonical(locals[*index].type);
    if (dereference) {
      if (!ast::is_pointer(in, type)) return false;
      type = in.canonical(ast::pointee_of(in, type));
    }
    return whole(type);
  };
  const auto initialize_record_operand = [&](ast::NameId name, ast::QualType type, u32& pos)
      -> std::expected<Initializer, IntReturnBodyError> {
    const auto range = scalar_initializer_range(tokens, pos);
    if (!range) return failure(unsupported_local_initializer, range.error());
    pos = range->next;
    return automatic_initializer(name, type, *range);
  };
  // N3096 §§6.2.1, 6.7.10. A standalone array publishes its bound
  // after the declarator. A member uses the containing object's name
  // for self-reference checks and needs no separate local slot.
  const auto array_initializer = [&](ast::NameId name, ast::QualType& array_type, std::optional<u32> index,
                                     u32 name_token, u32& pos, bool is_static,
                                     std::optional<ast::u64> alias_bound, const Initializer* member = nullptr)
      -> std::expected<Initializer, IntReturnBodyError> {
    const auto element = array_type;
    // N3096 §§6.7.6.2, 6.7.10. Check the target and expansion budget
    // before materializing elements, including a large unwritten tail.
    if (!alias_bound) ++pos;
    sema::Types types(in, target);
    const auto layout = sema::scalar_placement(target, types.rec(types.innermost_array_element(element)));
    if (!layout) return failure(unsupported_local_declarator, name_token);
    const auto bytes = layout->size;
    const auto fits = [&](ast::u64 count) {
      return count && count <= remaining_elements &&
             ast::array_size_fits(bytes, count, ast::ptrdiff_max_bytes(target));
    };
    const auto rank = types.array_rank(element);
    if (rank >= max_fixed_array_rank) return failure(unsupported_local_declarator, pos - 1);
    const auto row_layout = types.fixed_scalar_placement(element);
    if (!row_layout) return failure(unsupported_local_declarator, name_token);
    const auto bound_at = alias_bound ? name_token : pos;
    auto fixed_extent = alias_bound;
    if (!fixed_extent && is_static && kind(pos) != r_square) {
      // Check the original constant before conversion to size_t. Static
      // tables store constant handles without per-element InitList edges.
      pos = initializer_end(tokens, pos, r_square);
      if (kind(pos) != r_square) return failure(expected_static_array_bound_close, pos);
      if (pos == bound_at) return failure(expected_static_array_bound, pos);
      const auto bound = evaluate_static(std::nullopt, bound_at, pos);
      if (!bound)
        return std::unexpected(IntReturnBodyError{bound.error().token, expected_static_array_bound, bound.error().detail});
      const auto size = fixed_array_count(in, target, statics->compatibility, *bound, row_layout->size);
      if (!size) return failure(size.error() == ArrayBoundProblem::nonpositive
                                   ? nonpositive_static_array_bound : static_array_bound_too_large, bound_at);
      fixed_extent = *size;
    } else if (!fixed_extent && kind(pos) != r_square) {
      const auto size = block_extent(pos, row_layout->size);
      if (!size) return std::unexpected(size.error());
      fixed_extent = *size;
    }
    if (fixed_extent && !std::in_range<u32>(*fixed_extent))
      return failure(is_static ? dense_static_array_initializer_too_large : unsupported_local_declarator, bound_at);
    if (fixed_extent && !is_static && !fits(*fixed_extent)) return failure(unsupported_local_declarator, bound_at);
    u32 count = u32(fixed_extent.value_or(0));
    if (!alias_bound) ++pos;
    auto array_element = element;
    u32 scalar_count = count;
    u32 inferred_stride = 1;
    // N3096 §§6.7.6.2, 6.7.8. Charge even dimensions supplied by a
    // typedef. An inferred outer extent grows one complete row at a time.
    auto& scalars = count ? scalar_count : inferred_stride;
    if (rank && !is_static) {
      const auto width = row_layout->size / bytes;
      if (width > remaining_elements / scalars) return failure(unsupported_local_declarator, bound_at);
      scalars *= u32(width);
    }
    if (index && kind(pos) == l_square) {
      if (!admitted_integer_object(in, types.innermost_array_element(element)))
        return failure(unsupported_local_declarator, pos);
      const auto span = row_layout->size * (count ? count : 1);
      const auto rows = fixed_rows(element, pos, span, rank + 1, is_static ? nullptr : &scalars);
      if (!rows) return std::unexpected(rows.error());
      array_element = *rows;
    }
    if (!count && is_static) {
      const auto init = pos + 1;
      const bool list = kind(init) == l_brace && kind(init + 1) != r_brace;
      if (kind(pos) != equal || (!list && kind(init) != string_lit))
        return failure(expected_static_array_bound, bound_at);
    }
    // The bound sees any outer typedef until the declarator ends.
    if (index) slots.insert_or_assign(name, Binding{name_token, *index});
    // N3096 §§6.2.1/7, 6.7.10. Within a designator sizeof sees
    // the newly declared array. An inferred bound remains incomplete
    // until the closing brace, even after an earlier designator.
    array_type = count ? types.array(array_element, count) : types.array_unknown(array_element);
    if (is_static && count && !charge_static_array(in, target, statics->remaining_table_bytes, array_type, bytes))
      return failure(dense_static_array_initializer_too_large, bound_at);
    // N3096 §§6.2.4/3, 6.7.10/11. A static array without an
    // initializer has the same constant image as an empty list. The
    // dense storage was charged above, separately from automatic slots.
    const auto static_image = [&](ast::QualType type, std::vector<ast::ConstId>& constants) {
      return Initializer{.type = type, .constant = complete_static_array(in, target, type, constants)};
    };
    if (kind(pos) == semi || kind(pos) == comma) {
      if (!index) return failure(unsupported_local_initializer, pos);
      if (!count || callback_object(element)) return failure(missing_local_initializer, pos);
      if (is_static) {
        std::vector<ast::ConstId> empty;
        return static_image(array_type, empty);
      }
      remaining_elements -= scalar_count;
      return Initializer{array_type};
    }
    if (kind(pos) == eof || kind(pos) == r_brace) return failure(expected_semicolon, pos);
    if (index) {
      if (kind(pos) != equal) return failure(unsupported_local_declarator, pos);
      ++pos;
    }
    // Preserve row types and brace-relative offsets in the shared
    // InitList. An omitted row gets one row-typed ValueInit.
    const auto list_initializer = [&](this auto&& parse, ast::QualType type, bool nested, Initializer prior)
        -> std::expected<Initializer, IntReturnBodyError> {
      u32 init = pos;
      const auto shape = types.rec(type);
      const auto element = shape.inner;
      auto count = u32(shape.bound);
      const bool rows = ast::is_array(in, element);
      if (nested && stack::deep()) return failure(statement_nesting_too_deep, pos);
      // N3096 §§6.7.10/12, 6.3.1.3. Convert as for assignment to the
      // unqualified value type (including modulo conversion to unsigned
      // char). Keep qualifiers on the array element through decay and reads.
      const auto value_type = ast::without_cv(element);
      std::vector<ast::Child> elements;
      const bool braced = kind(pos) == l_brace;
      // N3096 §6.7.10. Both rows and fields may borrow the outer
      // braces. A field still pays its full expansion cost here.
      const bool elided = !braced && (nested || member);
      std::vector<ast::ConstId> constants;
      const auto finish = [&](u32 tail_at) -> std::expected<Initializer, IntReturnBodyError> {
        if (is_static) {
          if (!count) type = array_type = types.array(element, constants.size());
          if (braced) ++pos;
          return static_image(type, constants);
        }
        if (!count) {
          if (elements.empty()) return failure(unsupported_local_initializer, pos);
          count = u32(elements.size());
          type = array_type = types.array(element, count);
        }
        if (!nested) remaining_elements -= scalar_count ? scalar_count : count * inferred_stride;
        elements.resize(count);
        const bool partial = std::ranges::find(elements, ast::Child{}) != elements.end();
        if (elided) {
          const auto nodes = 1u + unsigned(partial);
          if (nodes > remaining_expansion_nodes) return failure(body_too_large, init);
          remaining_expansion_nodes -= nodes;
        }
        if (partial) {
          // A borrowed closing delimiter lies just outside the row.
          const auto zero = builder.add(ast::ValueInit{{value_type, ast::ValueCategory::prvalue, 0}}, elided ? 0 : 1);
          std::ranges::replace(elements, ast::Child{}, ast::Child{zero, tail_at});
        }
        if (braced) {
          if (kind(pos) != r_brace) return failure(unsupported_local_initializer, pos);
          ++pos;
        }
        // N3096 §6.7.10, N3220 §6.7.11. Clauses are indeterminately
        // sequenced. Choose increasing destination order for surviving
        // expressions. No clause can observe a partially initialized array.
        const auto list = builder.add(ast::InitList{{type, ast::ValueCategory::prvalue, 0}, builder.list(elements)}, pos - init);
        return Initializer{type, list, init};
      };
      if (braced) ++pos;
      // N3096 §§6.5.2.1, 6.7.10/15. In an automatic list only a
      // complete string clause initializes a whole character array.
      // Otherwise parse the expression and convert it to one element.
      const auto destination = ast::builtin_of(in, value_type);
      const bool character = destination && sema::ordinary_string_element(*destination);
      const auto string_end = ordinary_string_end(region, begin + pos);
      const auto after = string_end ? kind(*string_end - begin) : eof;
      if (!rows && kind(pos) == string_lit && !ast::is_pointer(in, element) &&
          (!string_end || is_static || (!braced && !elided) ||
           (character && (after == r_brace || after == comma)))) {
        // N3096 §6.7.10. Initialize independent elements from the decoded
        // run, including embedded zeros. An exact fit omits only the final
        // null, unlike C++ [dcl.init.string].
        const auto start = pos;
        if (!character || !string_end) return failure(unsupported_local_initializer, pos);
        const auto& units = region.literal(tokens[pos]).units;
        const auto length = units.size();
        if (!count && is_static) {
          const auto extent = length + 1;
          if (extent > ast::max_array_bytes(target, statics->compatibility))
            return failure(static_array_bound_too_large, pos);
          if (!charge_dense_initializer(statics->remaining_table_bytes, extent, 1))
            return failure(dense_static_array_initializer_too_large, pos);
          type = array_type = types.array(element, extent);
        } else if (!count && !fits(length + 1)) {
          return failure(unsupported_local_declarator, pos);
        }
        const auto copied = sema::string_initializer_count(length + 1, count ? count : length + 1,
                                                           sema::StringTerminator::if_room);
        if (!copied) return failure(unsupported_local_initializer, pos);
        pos = *string_end - begin;
        if (is_static) {
          if (braced) {
            if (kind(pos) == comma) ++pos;
            if (kind(pos) != r_brace) return failure(unsupported_local_initializer, pos);
            ++pos;
          }
          return Initializer{.type = type, .constant = static_string_array(in, target, type, units)};
        }
        if (*copied > remaining_expansion_nodes) return failure(body_too_large, start);
        remaining_expansion_nodes -= *copied;
        const auto append = [&](u32 unit) {
          const auto byte = sema::integer_literal_node(in, target, *destination, unit);
          elements.push_back({builder.add(byte, pos - start), start - init});
        };
        for (auto unit : units) append(unit);
        if (*copied > length) append(0);
        if (braced && kind(pos) == comma) ++pos;
        return finish(start - init);
      }
      if (!braced && !elided)
        return failure(is_static ? expected_static_array_initializer : unsupported_local_initializer, pos);
      // A string replaces a whole row, even without braces. Only
      // positional and designated cells can retain earlier values.
      constants = initial_row_values(in, braced, prior.constant);
      if (!braced && prior.node != ast::NodeId::none && ast::kind_of(prior.node) == ast::Nodes::index_of<ast::InitList>()) {
        // Preserve surviving expressions at their original relative sites.
        // A previously omitted row is ValueInit and has no edges to copy.
        init = prior.at;
        const auto old = builder.children(builder.get<ast::InitList>(prior.node).elems);
        elements.assign(old.begin(), old.end());
      }
      // The next positional clause follows the most recent designator,
      // even when it moves backwards. Keep the high-water mark separately
      // in elements.size() for arrays of unknown bound (N3096 §6.7.10).
      u32 next = 0;
      while (kind(pos) != r_brace) {
        const bool designated = kind(pos) == l_square;
        bool chained = false;
        const auto index_at = pos + unsigned(designated);
        if (designated) {
          auto absolute = begin + pos;
          const auto item = statics ? statics->source_item : ast::ItemId{};
          const auto limit = is_static ? ast::max_array_bytes(target, statics->compatibility) / bytes
                                       : remaining_elements;
          const auto selected = array_designator(in, target, region, item, absolute, end, ResolveIntLocal{resolve},
              call_context(), count, limit, rows ? l_square : eof, is_static ? dense_static_array_initializer_too_large
                                                       : unsupported_local_declarator);
          if (!selected) return std::unexpected(selected.error());
          pos = absolute - begin;
          next = selected->index;
          chained = selected->chained;
        }
        const u32 start = pos;
        if (count && next == count)
          return failure(is_static ? excess_static_array_initializer_elements : excess_local_array_initializer_elements, pos);
        if (rows) {
          if (kind(start) == r_brace || (kind(start) == l_square && !chained))
            return failure(unsupported_local_initializer, start);
          // A previously populated subtree pays once at its enclosing
          // brace. Further elided levels are included in that charge.
          Initializer previous{element};
          if (is_static) {
            if (!prepare_static_row(in, target, statics->compatibility, constants, next, count,
                                    statics->remaining_table_bytes, element, bytes))
              return failure(dense_static_array_initializer_too_large, index_at);
            previous.constant = constants[next];
            if (braced && previous.constant != ast::ConstId::none) {
              if (!charge_static_array(in, target, statics->remaining_table_bytes, element, 0))
                return failure(dense_static_array_initializer_too_large, start);
            }
          } else {
            if (!count && next >= remaining_elements / inferred_stride)
              return failure(unsupported_local_declarator, index_at);
            if (elements.size() <= next) elements.resize(next + 1);
            previous.node = elements[next].id;
            previous.at = init + elements[next].at;
            if (braced && elements[next] != ast::Child{}) {
              const auto row = types.fixed_scalar_placement(element);
              if (!row || row->size / bytes > remaining_replaced_elements)
                return failure(unsupported_local_initializer, start);
              remaining_replaced_elements -= u32(row->size / bytes);
            }
          }
          const auto value = parse(element, true, previous);
          if (!value) return std::unexpected(value.error());
          if (is_static) constants[next] = value->constant;
          else elements[next] = {value->node, value->at - init};
          ++next;
        } else {
          if (is_static) {
            if (!prepare_static_element(constants, next, count, statics->remaining_table_bytes, bytes))
              return failure(dense_static_array_initializer_too_large, index_at);
          } else if (!fits(next + 1)) return failure(unsupported_local_declarator, pos);
          const auto range = scalar_initializer_range(tokens, pos);
          if (!range) return failure(unsupported_local_initializer, range.error());
          if (start == range->next) return failure(unsupported_local_initializer, pos);
          pos = range->next;
          if (is_static) {
            const auto value = static_initializer(value_type, *range);
            if (!value && ast::is_pointer(in, value_type)) return std::unexpected(value.error());
            if (!value)
              return std::unexpected(IntReturnBodyError{value.error().token, nonconstant_static_array_initializer,
                                                         value.error().detail});
            constants[next++] = *value;
          } else {
            const auto value = automatic_initializer(name, value_type, *range);
            if (!value) return std::unexpected(value.error());
            // Check every clause before replacing the slot. C permits
            // omitting the entire evaluation of an overridden initializer.
            if (elements.size() <= next) elements.resize(next + 1);
            elements[next++] = {value->node, value->at - init};
          }
        }
        if (array_list_end(kind(pos), kind(pos + 1), braced, next, count) ||
            (elided && kind(pos) == comma && kind(pos + 1) == period)) break;
        if (kind(pos) != comma) return failure(unsupported_local_initializer, pos);
        ++pos;
      }
      return finish(pos - init);
    };
    return list_initializer(array_type, false, member ? *member : Initializer{array_type});
  };
  const auto scalar_initializer = [&](ast::NameId name, ast::QualType type, u32& pos, bool is_static,
                                      LiteralStorage* literals, bool assigned_reads)
      -> std::expected<Initializer, IntReturnBodyError> {
    const auto zero = [&] {
      return Initializer{.type = type, .constant = static_scalar_zero(in, target, type)};
    };
    if (kind(pos) == semi || kind(pos) == comma) return is_static ? zero() : Initializer{type};
    if (kind(pos) == eof || kind(pos) == r_brace) return failure(expected_semicolon, pos);
    if (kind(pos) != equal) return failure(unsupported_local_declarator, pos);
    const u32 init = ++pos;
    const auto range = scalar_initializer_range(tokens, init);
    if (!range) return failure(unsupported_local_initializer, range.error());
    if (range->next == init) return failure(missing_local_initializer, init);
    pos = range->next;
    if (kind(pos) != semi && kind(pos) != comma) return failure(expected_semicolon, pos);

    if (is_static) {
      const auto constant = static_initializer(type, *range);
      if (!constant) {
        const auto& error = constant.error();
        if (const auto* problem = std::get_if<IntExpressionProblem>(&error.problem)) {
          if (*problem == IntExpressionProblem::unresolved_identifier ||
              *problem == IntExpressionProblem::unsupported_nested_call)
            return failure(nonconstant_static_initializer, error.token - begin);
          if (*problem == IntExpressionProblem::incompatible_callback_assignment_value ||
              *problem == IntExpressionProblem::unsupported_callback_assignment_value)
            return std::unexpected(error);
          return failure(unsupported_local_initializer, error.token - begin);
        }
        return std::unexpected(error);
      }
      return Initializer{.type = type, .constant = *constant};
    }

    return automatic_initializer(name, type, *range, literals, assigned_reads);
  };
  // N3096 §6.7.10. Initialization converts to the unqualified
  // value type. Retain the declared field type for later access.
  const auto initializer_type = [&](const LocalStructBinding& record, ast::QualType declared) {
    const auto type = in.canonical(declared);
    return record.union_ && admitted_integer_object(in, type) ? ast::without_cv(type) : type;
  };
  const auto simple_integer_record = [&](this auto&& check, const LocalStructBinding& record, bool nested = false, bool arrays = false) -> bool {
    // N3096 §§6.3.1.1–3, 6.7.10. The ordinary automatic initializer
    // converts each value to its own field type before aggregate storage.
    return std::ranges::all_of(record.members, [&](const auto& field) {
      const auto type = initializer_type(record, field.type);
      if (ast::cv_of(type) != ast::Cv::none) return false;
      if (arrays && ast::is_array(in, type)) {
        const auto shape = sema::Types(in, target).rec(type);
        const auto element = in.canonical(shape.inner);
        if (!shape.bound) return false;
        if (nested && local_types && in.types.is<ast::TClass>(element)) {
          const auto row = local_types->nested(element);
          return row && !row->union_ && check(*row, false);
        }
        return admitted_integer_object(in, element);
      }
      if (nested && local_types && in.types.is<ast::TClass>(type)) {
        const auto child = local_types->nested(type);
        return child && check(*child, false);
      }
      return admitted_integer_value(in, type);
    });
  };
  // N3096 §6.7.10. Flat automatic lists can select the same
  // pointer fields by name as by position. Keep the existing limits
  // for nested paths, static constants and union alternatives.
  const auto flat_scalar_record = [&](const LocalStructBinding& record) {
    return std::ranges::all_of(record.members, [&](const auto& member) {
      const auto type = in.canonical(member.type);
      if (member.bit_width || ast::cv_of(type) != ast::Cv::none) return false;
      return admitted_integer_value(in, type) || callback_object(type) ||
             (ast::is_pointer(in, type) && (admitted_scalar_object(in, type) || record_pointer(in, type)));
    });
  };
  const auto record_rows = [&](const auto& parse, ast::NameId name, const LocalStructBinding& record,
                               ast::QualType element, u32& pos, u32 init, u32 count, bool is_static, bool partial,
                               std::vector<ast::Child>& rows, std::vector<ast::ConstId>& constants, const auto& charge)
      -> std::expected<void, IntReturnBodyError> {
    // N3096 §§6.6, 6.7.10. Selection changes the next row, never
    // the greatest index reached. A braced replacement starts afresh.
    u32 next = 0;
    bool designated = false;
    while (kind(pos) != r_brace) {
      bool chained = false;
      if (kind(pos) == l_square) {
        if (!designated && !simple_integer_record(record, !is_static)) return failure(unsupported_local_initializer, pos);
        designated = true;
        auto absolute = begin + pos;
        const auto item = statics ? statics->source_item : ast::ItemId{};
        const auto selected = array_designator(in, target, region, item, absolute, end, ResolveIntLocal{resolve},
            call_context(), count, std::numeric_limits<u32>::max(), period,
            is_static ? dense_static_array_initializer_too_large : unsupported_local_declarator);
        if (!selected) return std::unexpected(selected.error());
        pos = absolute - begin;
        next = selected->index;
        chained = selected->chained;
      }
      if (count && next == count) return failure(excess_local_array_initializer_elements, pos);
      const auto size = is_static ? constants.size() : rows.size();
      if (!count && next >= size) {
        if (const auto ok = charge(next + 1 - size); !ok) return std::unexpected(ok.error());
      }
      // Automatic clauses pay in record_initializer. Repeated static
      // rows also consume storage for the discarded aggregate values.
      if (is_static && next < size && constants[next] != ast::ConstId::none) {
        if (const auto ok = charge(1); !ok) return std::unexpected(ok.error());
      }
      Initializer prior{element};
      const bool copy = !is_static && !chained && record_operand_at(pos, record);
      const bool elided = !copy && kind(pos) != l_brace;
      if (elided) {
        if ((!designated && !simple_integer_record(record, !is_static)) || record.members.empty() ||
            kind(pos) == r_brace || (kind(pos) == period && !chained))
          return failure(unsupported_local_initializer, pos);
        designated = true;
        if (next < size) {
          if (is_static) prior.constant = constants[next];
          else {
            prior.node = rows[next].id;
            prior.at = rows[next].at + init;
          }
        }
      }
      const auto row = copy
          ? initialize_record_operand(name, element, pos)
          : parse(name, record, pos, is_static, elided ? &prior : nullptr);
      if (!row) return std::unexpected(row.error());
      if (is_static) {
        if (next >= size) constants.resize(next + 1, ast::ConstId::none);
        constants[next] = row->constant;
      } else {
        if (next >= size) rows.resize(next + 1, ast::Child{ast::NodeId::none, 0});
        rows[next] = {row->node, row->at - init};
      }
      ++next;
      // An elided array leaves its enclosing delimiter unconsumed.
      if (partial && (next == count || kind(pos) != comma || kind(pos + 1) == period ||
                      kind(pos + 1) == l_square || kind(pos + 1) == r_brace)) break;
      if (kind(pos) == comma) ++pos;
      else if (kind(pos) != r_brace) return failure(unsupported_local_initializer, pos);
    }
    return {};
  };
  const auto finish_rows = [&](ast::QualType type, ast::QualType element, const LocalStructBinding& record,
                               std::vector<ast::Child>& rows, u32 init, u32& pos, bool partial)
      -> std::expected<Initializer, IntReturnBodyError> {
    const auto omitted = u32(std::ranges::count(rows, ast::NodeId::none, &ast::Child::id));
    if (omitted) {
      // The shared zero node still entails field lifetime work for
      // every omitted row. Bound that work like explicit row clauses.
      if (record.members.size() > remaining_elements / omitted) return failure(unsupported_local_initializer, pos);
      remaining_elements -= u32(omitted * record.members.size());
      const auto zero = builder.add(ast::ValueInit{{ast::without_cv(element), ast::ValueCategory::prvalue, 0}}, 1);
      for (auto& row : rows) if (row.id == ast::NodeId::none) row = {zero, pos - init - unsigned(partial)};
    }
    if (!partial) ++pos;
    const ast::ExprInfo info{type, ast::ValueCategory::prvalue, 0};
    return Initializer{type, builder.add(ast::InitList{info, builder.list(rows)}, pos - init), init};
  };
  // A subsequent designator may replace the last projection of a
  // copied value. Track its producer only within this analysis, so
  // replacement can still evaluate it once without reading a member.
  std::unordered_map<ast::NodeId, ast::NodeId> copy_producers;
  // N3096 §6.7.10. Each brace pair owns its child offsets. Positional
  // union lists expose only the first member. As for automatic arrays,
  // choose declaration order for the indeterminately sequenced surviving
  // expressions. The shared InitList records that choice after C analysis.
  const auto record_initializer = [&](this auto&& parse, ast::NameId name, const LocalStructBinding& record, u32& pos,
                                      bool is_static = false, const Initializer* partial = nullptr)
      -> std::expected<Initializer, IntReturnBodyError> {
    auto init = pos;
    if (!partial && kind(init) != l_brace) return failure(unsupported_local_initializer, init);
    // Completed by-value record paths already have a bounded depth.
    if (stack::deep()) return failure(statement_nesting_too_deep, init);
    if (!partial) ++pos;
    std::vector<ast::Child> elements;
    std::vector<ast::ConstId> constants;
    if (is_static) {
      if (partial) constants = initial_row_values(in, false, partial->constant);
      constants.resize(record.members.size(), ast::ConstId::none);
    } else {
      if (record.members.size() > remaining_elements) return failure(unsupported_local_initializer, init);
      remaining_elements -= u32(record.members.size());
      const bool overlay = kind(pos) == period;
      if (partial && partial->node != ast::NodeId::none &&
          ast::kind_of(partial->node) == ast::Nodes::index_of<ast::InitList>()) {
        const auto old = builder.children(builder.get<ast::InitList>(partial->node).elems);
        // N3096 §6.7.10/18–22. Positional continuation onto a
        // previously copied row replaces the copy. A braced row
        // preserves explicit siblings. GCC has already discarded
        // the producer and keeps the explicitly patched fields.
        if (!overlay && std::ranges::any_of(old, [&](auto child) { return copy_producers.contains(child.id); })) {
          elements.resize(record.members.size());
        } else {
          init = partial->at;
          elements.assign(old.begin(), old.end());
        }
      } else {
        elements.resize(record.members.size());
        // N3096 §6.7.10 and WG14 DR 413. A leaf designator
        // overrides that field only. An elided positional initializer
        // of the row itself starts a fresh aggregate instead.
        if (partial && overlay && partial->node != ast::NodeId::none &&
            ast::kind_of(partial->node) != ast::Nodes::index_of<ast::ValueInit>()) {
          const auto integer = ast::builtin(in, ast::Builtin::int_);
          if (record.union_ || record.flexible || record.members.size() != 2 ||
              !std::ranges::all_of(record.members, [&](const auto& member) {
                return !member.bit_width && in.canonical(member.type) == integer;
              }))
            return failure(unsupported_local_initializer, pos);
          // #4934. GCC 16 discards the copy. Spec and Clang keep
          // exactly one field. Materialize once using the same node
          // as a trivial C++ temporary, at the original copy site.
          if (!statics || statics->compatibility != ast::Compatibility::gcc) {
            if (!lookup_member || kind(pos + 1) != identifier) return failure(unsupported_local_initializer, pos);
            const auto selected = lookup_member->find(record.type, name_at(pos + 1), false);
            if (!selected || selected->ordinal >= 2) return failure(unsupported_local_initializer, pos + 1);
            const u32 keep = 1 - selected->ordinal;
            const auto width = builder.width(partial->node);
            init = partial->at;
            const ast::ExprInfo object{ast::without_cv(record.type), ast::ValueCategory::xvalue, 0};
            const auto base = builder.add(ast::Materialize{object, ast::EntityId::none, 0, {partial->node, 0}}, width);
            const ast::ExprInfo field{integer, ast::ValueCategory::xvalue, 0};
            const auto access = sema::field_access_node(field, record.members[keep], keep, false, false, {base, 0});
            const auto read = ast::builtin_conversion(builder.add(access, width), ast::ConversionKind::lvalue_to_rvalue,
                                                       integer);
            elements[keep] = {builder.add(read, width), 0};
            copy_producers.emplace(elements[keep].id, base);
          }
        }
      }
    }
    // N3096 §6.7.10. A designator selects a physical slot, including
    // after the last positional field. Validate overwritten clauses
    // before replacing them. An overridden expression need not run.
    // N3096 §6.7.10. Slot zero stores the surviving union clause.
    // Its physical field can change on every designator. Positional
    // continuation still ends after the single initialized member.
    u32 union_member = 0;
    bool designated = false;
    for (std::size_t i = 0; i < record.members.size() || kind(pos) == period; ++i) {
      bool chained = false;
      bool indexed = false;
      std::optional<sema::FieldRec> variant;
      if (kind(pos) == period) {
        if (!lookup_member || !local_types) return failure(unsupported_local_initializer, pos);
        if (!designated) {
          if (!record.union_ && !simple_integer_record(record, !is_static, !is_static) &&
              (is_static || !flat_scalar_record(record)))
            return failure(unsupported_local_initializer, pos);
          designated = true;
        }
        if (kind(++pos) != identifier) return failure(unsupported_local_initializer, pos);
        const auto field = lookup_member->find(record.type, name_at(pos), record.union_);
        if (!field) return failure(unsupported_local_initializer, pos);
        if (!field->enclosing.empty()) {
          // N3096 §§6.7.2.1, 6.7.10. Enter the physical anonymous
          // member, then let its own cursor consume the written name.
          // The child records the leaf declaration and resumes at its
          // successor. A union instead exhausts its single slot.
          if (is_static || record.union_ || field->enclosing.front().ordinal >= record.members.size())
            return failure(unsupported_local_initializer, pos);
          i = field->enclosing.front().ordinal;
          --pos;
          chained = true;
        } else {
          if (record.union_) {
            if (record.members.size() != 1)
              return failure(unsupported_local_initializer, pos);
            i = 0;
            union_member = field->ordinal;
            variant = field->field;
          } else {
            if (field->ordinal >= record.members.size()) return failure(unsupported_local_initializer, pos);
            i = field->ordinal;
          }
          local_types->note_designator(begin + pos, field->declaration_token);
          chained = kind(++pos) == period;
          indexed = kind(pos) == l_square;
          if (!chained && !indexed) {
            if (kind(pos) != equal) return failure(unsupported_local_initializer, pos);
            if (kind(++pos) == r_brace) return failure(unsupported_local_initializer, pos);
          }
        }
      }
      const sema::FieldRec& member = variant ? *variant : static_cast<const sema::FieldRec&>(record.members[i]);
      const auto type = initializer_type(record, member.type);
      if (variant && (member.bit_width || !admitted_integer_value(in, type)))
        return failure(unsupported_local_initializer, pos);
      const bool pointer = ast::is_pointer(in, type);
      const bool callback = pointer && ast::is_function(in, ast::pointee_of(in, type));
      if (ast::cv_of(type) != ast::Cv::none)
        return failure(unsupported_local_initializer, pos);
      // The record declaration checked the nonfixed enum's compatible
      // integer. Keep its nominal type through assignment conversion.
      const bool enumeration = in.types.is<ast::TEnum>(type);
      std::optional<LocalStructBinding> child;
      const bool array = ast::is_array(in, type);
      if (indexed && !array) return failure(unsupported_local_initializer, pos);
      if (array) {
        // N3096 §§6.7.2.1, 6.7.10. The completed containing record
        // already accounts for the padded extent. A single ValueInit
        // covers the array, without synthesizing a list per element.
        const sema::Types types(in, target);
        const auto leaf = types.innermost_array_element(type);
        // N3096 §6.7.10. Empty initialization writes the initial value
        // even for const elements. Keep their type on the ValueInit so
        // later decay and assignment still see the qualification.
        if (ast::cv_of(leaf) != ast::Cv::none && leaf != ast::builtin(in, ast::Builtin::int_, ast::Cv::const_))
          return failure(unsupported_local_initializer, pos);
        if (in.types.is<ast::TClass>(leaf)) {
          if (!types.rec(type).bound || !local_types || !local_types->nested(leaf))
            return failure(unsupported_local_initializer, pos);
        } else if (!types.fixed_scalar_placement(type)) {
          return failure(unsupported_local_initializer, pos);
        }
      } else if (in.types.is<ast::TClass>(type)) {
        if (local_types) child = local_types->nested(type);
        if (!child) return failure(unsupported_local_initializer, pos);
      } else if (!(enumeration || admitted_scalar_object(in, type) || callback || record_pointer(in, type))) {
        return failure(unsupported_local_initializer, pos);
      }
      // N3096 §§6.6, 6.7.10. A later designator may overwrite
      // any earlier slot. Validate every written clause and fill
      // omissions only after visiting the entire list.
      if (kind(pos) == r_brace) continue;
      if (child && !is_static && !chained && record_operand_at(pos, *child)) {
        const auto copy = initialize_record_operand(name, type, pos);
        if (!copy) return std::unexpected(copy.error());
        elements[i] = {copy->node, copy->at - init};
      } else if (chained || (child && kind(pos) != l_brace)) {
        // N3096 §6.7.10. Elision and a path both continue in the child.
        // A new brace pair below instead replaces the entire child.
        if (!child || is_static) return failure(unsupported_local_initializer, pos + 1);
        if (!chained && (kind(pos) == period || child->members.empty() || !simple_integer_record(*child, true)))
          return failure(unsupported_local_initializer, pos);
        const Initializer prior{type, elements[i].id, init + elements[i].at};
        const auto field = parse(name, *child, pos, false, &prior);
        if (!field) return std::unexpected(field.error());
        elements[i] = {field->node, field->at - init};
      } else if (is_static) {
        const auto range = scalar_initializer_range(tokens, pos);
        if (!range) return failure(unsupported_local_initializer, range.error());
        const auto value = static_initializer(type, *range);
        if (!value) return std::unexpected(value.error());
        constants[i] = static_member_value(in, target, member, *value);
        pos = range->next;
      } else if (array || child) {
        const auto open = pos;
        if (kind(pos) == l_brace && kind(pos + 1) == r_brace) {
          elements[i] = {empty_initializer(type, open).node, open - init};
          pos += 2;
        } else if (array) {
          const auto shape = sema::Types(in, target).rec(type);
          auto element = in.canonical(shape.inner);
          if (!shape.bound || (!indexed && kind(pos) == l_square))
            return failure(unsupported_local_initializer, open);
          const Initializer prior{type, elements[i].id, init + elements[i].at};
          const auto initialize_array = [&]() -> std::expected<Initializer, IntReturnBodyError> {
            if (admitted_integer_object(in, element))
              return array_initializer(name, element, std::nullopt, open, pos, false, shape.bound, &prior);
            // N3096 §6.7.10. The containing record already owns the
            // storage. Charge each expansion, including replacements,
            // before materializing the checked fixed array.
            if (!local_types || !in.types.is<ast::TClass>(element) || shape.bound > remaining_elements)
              return failure(unsupported_local_initializer, open);
            const auto row = local_types->nested(element);
            if (!row || row->union_ || !simple_integer_record(*row))
              return failure(unsupported_local_initializer, open);
            remaining_elements -= u32(shape.bound);
            const bool elided = kind(pos) != l_brace;
            u32 base = open;
            std::vector<ast::Child> rows;
            if (!elided) ++pos;
            else if (indexed && prior.node != ast::NodeId::none &&
                     ast::kind_of(prior.node) == ast::Nodes::index_of<ast::InitList>()) {
              base = prior.at;
              const auto old = builder.children(builder.get<ast::InitList>(prior.node).elems);
              rows.assign(old.begin(), old.end());
            }
            std::vector<ast::ConstId> unused;
            const auto fixed = [&](ast::u64) -> std::expected<void, IntReturnBodyError> {
              return failure(unsupported_local_initializer, open);
            };
            if (const auto ok = record_rows(parse, name, *row, element, pos, base, u32(shape.bound),
                                            false, elided, rows, unused, fixed); !ok)
              return std::unexpected(ok.error());
            rows.resize(u32(shape.bound), ast::Child{ast::NodeId::none, 0});
            return finish_rows(type, element, *row, rows, base, pos, elided);
          };
          const auto field = initialize_array();
          if (!field) return std::unexpected(field.error());
          elements[i] = {field->node, field->at - init};
        } else {
          if (!child) return failure(unsupported_local_initializer, open);
          const auto field = parse(name, *child, pos);
          if (!field) return std::unexpected(field.error());
          elements[i] = {field->node, open - init};
        }
      } else {
        const auto range = scalar_initializer_range(tokens, pos);
        if (!range) return failure(unsupported_local_initializer, range.error());
        if (!range->empty_braces() && !admitted_integer_value(in, type)) {
          auto token = range->begin;
          if (kind(token) == plus || kind(token) == minus) ++token;
          const bool literal = kind(token) == int_lit;
          const bool single = token == range->begin;
          // N3096 §§6.2.1, 6.3.2.1, 6.7.10. A nonvolatile integer
          // read has no side effects. Let automatic_initializer handle
          // the actual read, self-reference check and assignment conversion.
          const auto named_clause = [&](ast::NameId operand) {
            if (callback) return true;
            // N3096 §§6.3.2.1, 6.5.16.1, 6.7.10. A pointer parameter
            // uses the same read and destination checks as a scalar
            // declaration. Never discard a volatile pointer read.
            if (pointer) {
              const auto index = find_local(operand);
              if (!index || !(locals[*index].flags & sema::local_flag::parameter)) return false;
              const auto source = in.canonical(locals[*index].type);
              return ast::is_pointer(in, source) && !sema::Types::is_volatile(source);
            }
            if (const auto index = find_local(operand))
              return operand == name || admitted_integer_object(in, locals[*index].type);
            return !hidden(operand);
          };
          const bool named = single && kind(token) == identifier && named_clause(name_at(token));
          if (token + 1 != range->end ||
              !(literal || named || (single && pointer && kind(token) == kw_nullptr)))
            return failure(unsupported_local_initializer, pos);
        }
        const auto field = automatic_initializer(name, type, *range);
        if (!field) return std::unexpected(field.error());
        if (const auto prior = copy_producers.find(elements[i].id); prior != copy_producers.end()) {
          // N3096 §6.7.10. Spec and Clang evaluate a whole copy
          // retained by a partial override, even if later field
          // designators ultimately replace all its members (#4934).
          const auto producer = prior->second;
          const ast::ExprInfo info{type, ast::ValueCategory::prvalue, 0};
          const ast::OrderedBinary comma{info, ast::OrderedOp::comma, {producer, 0}, {field->node, field->at - init}};
          elements[i] = {builder.add(comma, range->next - init), 0};
          copy_producers.emplace(elements[i].id, producer);
        } else elements[i] = {field->node, field->at - init};
        pos = range->next;
      }
      // N3096 §6.7.10. Without braces, the next designator belongs
      // to the enclosing aggregate. Leave its comma for that cursor.
      if (partial && (i + 1 == record.members.size() || kind(pos) != comma ||
                      kind(pos + 1) == l_square || kind(pos + 1) == period || kind(pos + 1) == r_brace)) break;
      if (kind(pos) == comma) ++pos;
      else if (kind(pos) != r_brace) return failure(unsupported_local_initializer, pos);
    }
    if (!partial && kind(pos) != r_brace)
      return failure(record.union_ ? excess_union_initializer : excess_record_initializer, pos);
    for (std::size_t i = 0; i < record.members.size(); ++i) {
      if (is_static) {
        if (constants[i] == ast::ConstId::none)
          constants[i] = static_scalar_zero(in, target, in.canonical(record.members[i].type));
        continue;
      }
      if (elements[i] != ast::Child{}) continue;
      if (!remaining_expansion_nodes) return failure(body_too_large, init);
      --remaining_expansion_nodes;
      const ast::ExprInfo info{in.canonical(record.members[i].type), ast::ValueCategory::prvalue, 0};
      // An elided row owns no closing brace. Keep the synthetic
      // zero on its last token, never on the enclosing delimiter.
      elements[i] = {builder.add(ast::ValueInit{info}, 1), pos - init - unsigned(partial != nullptr)};
    }
    if (!partial) ++pos;
    if (is_static) {
      sema::Types types(in, target);
      return Initializer{.type = record.type, .constant = sema::Values(in, types).aggregate(record.type, constants, union_member)};
    }
    const ast::ExprInfo info{record.type, ast::ValueCategory::prvalue, 0};
    return Initializer{record.type, builder.add(ast::InitList{info, builder.list(elements), union_member}, pos - init), init};
  };
  // N3096 §§6.2.4, 6.7.10. Both static structures and array rows keep
  // a complete padded image and dense handles for their scalar members.
  const auto charge_static_records = [&](const LocalStructBinding& record, ast::u64 count) {
    auto& bytes = statics->remaining_table_bytes;
    return charge_dense_initializer(bytes, count, record.size) &&
           ast::array_size_fits(record.members.size(), count, bytes) &&
           charge_dense_initializer(bytes, count * record.members.size(), 0);
  };
  const auto supported_static_record_field = [&](ast::QualType type) {
    return ast::cv_of(type) == ast::Cv::none && admitted_scalar_object(in, type);
  };
  const auto ordinary_static_field = [&](const auto& field) {
    const auto type = in.canonical(field.type);
    return !field.bit_width && !ast::is_pointer(in, type) && supported_static_record_field(type);
  };
  // N3096 §§6.2.1/7, 6.7.6.2, 6.7.10. The bound sees the outer
  // name. An unknown bound remains incomplete through the last row.
  const auto record_array_initializer = [&](u32 index, u32 name_token, u32& pos, const LocalStructBinding& record,
                                            bool is_static)
      -> std::expected<Initializer, IntReturnBodyError> {
    auto& local = locals[index];
    const auto element = local.type;
    const auto bound_at = ++pos;
    u32 count = 0;
    // N3096 §§6.7.6.2, 6.7.10. Charge explicit bounds once and
    // inferred bounds one padded row at a time, before expansion.
    const auto charge = [&](ast::u64 extent) -> std::expected<void, IntReturnBodyError> {
      if (is_static) {
        if (!charge_static_records(record, extent))
          return failure(dense_static_array_initializer_too_large, bound_at);
      } else {
        if (extent > remaining_elements) return failure(unsupported_local_declarator, bound_at);
        if (!charge_records(record, extent)) return failure(local_struct_storage_limit, name_token);
        remaining_elements -= u32(extent);
      }
      return {};
    };
    if (kind(pos) != r_square) {
      const auto extent = block_extent(pos, record.size);
      if (!extent) return std::unexpected(extent.error());
      if (const auto ok = charge(*extent); !ok) return std::unexpected(ok.error());
      count = u32(*extent);
    }
    ++pos;
    sema::Types types(in, target);
    local.type = count ? types.array(element, count) : types.array_unknown(element);
    slots.insert_or_assign(local.name, Binding{name_token, index});
    std::vector<ast::ConstId> constants;
    std::vector<ast::ConstId> zero_fields;
    if (is_static) {
      if (record.members.empty()) return failure(unsupported_local_declarator, bound_at);
      for (const auto& field : record.members) {
        const auto type = in.canonical(field.type);
        if (!supported_static_record_field(type)) return failure(unsupported_local_initializer, name_token);
        zero_fields.push_back(static_scalar_zero(in, target, type));
      }
    }
    const auto complete = [&] {
      sema::Values values(in, types);
      if (!count) local.type = types.array(element, constants.size());
      if (count) constants.resize(count, ast::ConstId::none);
      if (std::ranges::find(constants, ast::ConstId::none) != constants.end())
        std::ranges::replace(constants, ast::ConstId::none, values.aggregate(record.type, zero_fields));
      return Initializer{.type = local.type, .constant = values.aggregate(local.type, constants)};
    };
    // N3096 §§6.2.4, 6.7.10. Use the same absent initializer as
    // other automatic arrays. Only an initializer can infer the bound.
    if (kind(pos) == semi || kind(pos) == comma) {
      if (!count) return failure(missing_local_initializer, pos);
      if (is_static) return complete();
      if (sema::Types::is_const(element)) return failure(unsupported_local_declarator, name_token);
      return Initializer{local.type};
    }
    if (kind(pos) != equal) return failure(unsupported_local_declarator, bound_at - 1);
    const auto init = ++pos;
    if (kind(init) != l_brace) return failure(unsupported_local_initializer, init);
    ++pos;
    if (kind(pos) == r_brace) {
      if (!count) return failure(unsupported_local_declarator, bound_at);
      ++pos;
      if (is_static) return complete();
      return empty_initializer(local.type, init);
    }
    std::vector<ast::Child> rows;
    if (const auto ok = record_rows(record_initializer, local.name, record, element, pos, init, count,
                                    is_static, false, rows, constants, charge); !ok)
      return std::unexpected(ok.error());
    if (is_static) {
      ++pos;
      return complete();
    }
    if (!count) local.type = types.array(element, rows.size());
    else rows.resize(count, ast::Child{ast::NodeId::none, 0});
    return finish_rows(local.type, element, record, rows, init, pos, false);
  };
  struct LabelPoint {
    ast::NameId name;
    u32 at;
    JumpPath path;
    ast::EntityId scope = ast::EntityId::none;
  };
  std::vector<LabelPoint> labels, jumps;
  // Bound linear lookup and the cleanup snapshots kept by native lowering.
  u32 remaining_snapshots = 65536;
  // N3096 §§6.2.4, 6.5.2.5. Each expanded occurrence owns one
  // unnamed local per activation. Its lifetime starts before any label
  // or branch. The initializer remains in the written expression.
  u32 returns_seen = 0;
  const auto static_integer = [&](ScalarInitializerRange range) -> std::expected<ast::ConstId, IntExpressionError> {
    const auto value = static_initializer(ast::builtin(in, ast::Builtin::int_),
                                          {range.begin - begin, range.end - begin, range.next - begin});
    if (!value) return std::unexpected(IntExpressionError{value.error().token,
                                                          IntExpressionProblem::unsupported_compound_literal_initializer});
    return *value;
  };
  const auto persistent_integer = statics ? std::optional{LiteralStorage::StaticInteger{static_integer}} : std::nullopt;
  const auto literal_record = [&](u32 tag, u32 brace, ast::NameId initializing, bool persistent)
      -> std::expected<LiteralStorage::Record, IntExpressionError> {
    using enum IntExpressionProblem;
    // N3096 §§6.2.3, 6.5.2.5. Only an explicit struct specifier
    // bypasses ordinary shadowing of an alias with the same spelling.
    const bool tagged = kind(tag - begin - 1) == kw_struct;
    const auto alias = tagged ? std::nullopt : record_alias(tag - begin);
    if (!tagged && (!alias || ast::cv_of(in.canonical(*alias)) != ast::Cv::none))
      return std::unexpected(IntExpressionError{tag, unsupported_compound_literal_type});
    const auto record = named_record(tag, alias);
    if (alias && (!record || record->union_))
      return std::unexpected(IntExpressionError{tag, unsupported_compound_literal_type});
    if (!record || !record->align) return std::unexpected(IntExpressionError{tag, incomplete_compound_literal_type});
    // Reuse the by-value layout check for fixed int arrays too. The
    // declaration initializer already emits their typed ValueInit.
    const auto* layout = lookup_member ? lookup_member->complete(record->type) : nullptr;
    const auto array_record = [&] {
      if (!layout || !layout->integer_parameter_shape || record->members.size() != 1) return false;
      const auto field = in.canonical(record->members.front().type);
      sema::Types types(in, target);
      return types.is_array(field) && in.canonical(types.rec(field).inner) == ast::builtin(in, ast::Builtin::int_);
    }();
    if (record->flexible || (!array_record && !simple_integer_record(*record, true)))
      return std::unexpected(IntExpressionError{tag, unsupported_compound_literal_type});
    // Static storage needs one dense image. Automatic storage also
    // needs copy scratch for every evaluation of the expression.
    if (persistent) {
      if (record->union_ || record->members.empty() ||
          !std::ranges::all_of(record->members, ordinary_static_field) || !charge_static_records(*record, 1))
        return std::unexpected(IntExpressionError{tag, unsupported_compound_literal_type});
    } else if (!charge_records(*record, 2)) {
      return std::unexpected(IntExpressionError{tag, unsupported_compound_literal_type});
    }
    auto pos = brace - begin;
    const auto init = record_initializer(initializing, *record, pos, persistent);
    if (!init) {
      const auto& error = init.error();
      if (const auto* problem = std::get_if<IntExpressionProblem>(&error.problem))
        return std::unexpected(IntExpressionError{error.token, *problem, std::nullopt, std::nullopt,
                                                  error.prior_token, error.callee_token});
      return std::unexpected(IntExpressionError{error.token, unsupported_compound_literal_initializer});
    }
    return LiteralStorage::Record{record->type, init->node, init->constant};
  };
  const auto publish_literals = [&](Scope& owner, const LiteralStorage& pending, u32 at) -> std::expected<void, IntReturnBodyError> {
    const auto count = pending.slots.size();
    if (!count) return {};
    // Earlier labels and gotos also carry these block-entry lifetimes.
    const auto cost = (labels.size() + jumps.size()) * count;
    if (cost > remaining_snapshots) return failure(label_budget_exceeded, at);
    remaining_snapshots -= u32(cost);
    const auto name = in.names.intern("");
    for (const auto& [type, constant, token] : pending.slots) {
      const auto slot = u32(locals.size());
      if (constant != ast::ConstId::none) {
        // Keep the private spelling out of ordinary identifier lookup.
        // The enclosing function and occurrence ordinal own the symbol.
        const auto key = in.names.intern("__ycxx.compound");
        const auto entity = statics->bind(key, type, slot, token);
        const auto declaration = builder.add(ast::StaticVar{slot, {}, constant, ast::EntityId::none, false}, 1);
        locals.push_back({key, type, entity, declaration, 0});
        const auto storage = builder.add(ast::DeclStmt{builder.list({{declaration, 0}})}, 1);
        owner.literal_storage->push_back({storage, token - begin - owner.first});
        continue;
      }
      const auto declaration = builder.add(ast::LocalVar{slot, {}, ast::EntityId::none}, 0);
      locals.push_back({name, type, ast::EntityId::none, declaration, ast::local_flag::indeterminate});
      const auto storage = builder.add(ast::DeclStmt{builder.list({{declaration, 0}})}, 0);
      owner.literal_storage->push_back({storage, 0});
    }
    return {};
  };
  const auto declaration = [&](u32 at, Scope& scope, bool assigned_reads)
      -> std::expected<std::pair<ast::NodeId, u32>, IntReturnBodyError> {
    // N3096 §§6.7.11, 6.8.2. A static assertion observes the current
    // bindings but declares no local and introduces no lifetime barrier.
    if (kind(at) == kw_static_assert && local_types) {
      auto cursor = begin + at;
      if (!local_types->check_assertion(cursor, call_context()))
        return failure(unsupported_local_declarator, at);
      return success(std::pair{builder.add(ast::DeclStmt{builder.list({})}, cursor - begin - at), cursor - begin});
    }
    // N3096 §§6.2.3, 6.7.2.3. A standalone forward declaration
    // introduces a block tag even if a different outer tag is visible.
    // It allocates no local and creates no jump or lifetime barrier.
    if ((kind(at) == kw_struct || kind(at) == kw_union) &&
        kind(at + 1) == identifier && kind(at + 2) == semi && local_types) {
      if (!local_types->declare_tag(begin + at, begin + scope.first))
        return failure(unsupported_local_declarator, at);
      return success(std::pair{builder.add(ast::DeclStmt{builder.list({})}, 3), at + 3});
    }
    // N3096 §§6.2.1/7, 6.2.3, 6.7.2.2, 6.8.2. Each enumerator
    // enters the current block only after its own initializer has
    // been checked. A nested block restores the previous binding.
    if (kind(at) == kw_enum && kind(at + 1) == l_brace && local_types) {
      const auto previous = [&](ast::NameId name) -> std::optional<u32> {
        const auto prior = binding(name);
        if (!prior || prior->at < scope.first) return std::nullopt;
        if (prior->at) return begin + prior->at;
        return prototype.parameters[std::get<u32>(prior->value)].name;
      };
      const auto publish = [&](ast::NameId name, u32 token, IntEnumerator value) {
        if (scope.nested) scope.previous.emplace_back(name, binding(name));
        slots.insert_or_assign(name, Binding{token - begin, value});
      };
      auto cursor = begin + at;
      if (!local_types->define_enumerators(cursor, call_context(), previous, publish))
        return failure(unsupported_local_declarator, at);
      const auto next = cursor - begin;
      return success(std::pair{builder.add(ast::DeclStmt{builder.list({})}, next - at), next});
    }
    BuiltinSpecifiers specs;
    u32 pos = at;
    auto storage = eof;
    while (true) {
      const auto spec = kind(pos);
      if (spec == kw_static || spec == kw_typedef || spec == kw_extern) {
        if (storage != eof || (spec == kw_static && !statics)) return failure(unsupported_local_declarator, pos);
        storage = spec;
      } else if (!specs.add(spec, pos, LookupTypedef{object_alias})) {
        break;
      }
      ++pos;
    }
    if (returns_record_pointer && storage != eof) return failure(unsupported_local_declarator, at);
    const bool is_static = storage == kw_static;
    auto resolved = specs.resolve(in);
    if (!resolved) return failure(unsupported_local_declarator, resolved.error().token);
    // N3096 §§6.2.3, 6.7.2.3, 6.7.6.1. A tag uses its own namespace.
    // Resolve the base here, then let the normal declarator qualify the
    // pointer separately and bind the automatic slot, even for an opaque tag.
    // N3096 §§6.2.3, 6.7.2.3. Resolve the tag independently of
    // ordinary names, then use the enum typedef declarator below.
    if (kind(pos) == kw_enum) {
      if (*resolved || kind(pos + 1) != identifier) return failure(unsupported_local_declarator, pos);
      ++pos;
      const auto enumeration = local_types ? local_types->enum_tag(begin + pos) : std::nullopt;
      if (!enumeration) return failure(unknown_local_enum_tag, pos);
      ++pos;
      while (kind(pos) == kw_const || kind(pos) == kw_volatile) {
        specs.add(kind(pos), pos);
        ++pos;
      }
      *resolved = in.qualified(enumeration->type, specs.qualifiers());
    }
    LocalStructBinding record_binding{};
    const LocalStructBinding* tagged = nullptr;
    // N3096 §6.7.8. Once an ordinary name resolves to a structure
    // synonym, both spellings share automatic objects, pointers and arrays.
    const auto alias = *resolved ? std::nullopt : record_alias(pos);
    // N3096 §6.7.2.3. A tagless definition creates one fresh type
    // for the entire declarator list, without installing a tag.
    const bool tagless = (kind(pos) == kw_struct || (!is_static && kind(pos) == kw_union)) &&
                         kind(pos + 1) == l_brace && local_types;
    if (alias || kind(pos) == kw_struct || kind(pos) == kw_union) {
      // N3096 §§6.2.1, 6.2.4, 6.8.2. Ordinary blocks and loops use
      // the same saved bindings and slot lifetimes as scalar locals.
      // Keep switch entry out until bypassed pointer initialization is modeled.
      if (*resolved || scope.switch_entry || (returns_record && is_static))
        return failure(unsupported_local_declarator, pos);
      // N3096 §§6.2.1, 6.7.2.3. Bind before checking the members,
      // so a pointer can name its own still-incomplete record.
      const bool definition = !alias && local_types && kind(pos + 1) == identifier && kind(pos + 2) == l_brace;
      if (storage == kw_extern && (tagless || definition)) return failure(unsupported_local_declarator, pos);
      if (tagless || definition) {
        auto cursor = begin + pos;
        if (definition && !local_types->declare_tag(cursor, begin + scope.first))
          return failure(unsupported_local_declarator, pos);
        const auto found = local_types->define(cursor, call_context());
        if (!found) return failure(unsupported_local_declarator, pos);
        record_binding = *found;
        pos = cursor - begin;
        if (definition && kind(pos) == semi) {
          if (storage != eof || specs.qualifiers() != ast::Cv::none) return failure(unsupported_local_declarator, at);
          return success(std::pair{builder.add(ast::DeclStmt{builder.list({})}, pos + 1 - at), pos + 1});
        }
      } else {
        if (!alias && kind(++pos) != identifier) return failure(unsupported_local_declarator, pos);
        // N3096 §§6.7.2.3, 6.7.8. Pointer and typedef declarators
        // can introduce a tag even when qualifiers follow its name.
        auto after = pos + 1;
        while (kind(after) == kw_const || kind(after) == kw_volatile) ++after;
        if (!alias && local_types && (kind(after) == star || storage == kw_typedef) &&
            !local_types->declare_tag(begin + pos - 1, begin + scope.first))
          return failure(unsupported_local_declarator, pos);
        const auto found = named_record(begin + pos, alias);
        if (!found)
          return failure(alias ? unsupported_local_declarator :
                         kind(pos - 1) == kw_union ? unknown_local_union_tag : unknown_local_struct_tag, pos);
        record_binding = *found;
        ++pos;
      }
      tagged = &record_binding;
      while (kind(pos) == kw_const || kind(pos) == kw_volatile) {
        specs.add(kind(pos), pos);
        ++pos;
      }
      *resolved = in.qualified(tagged->type, specs.qualifiers());
      // A typedef may already carry const. The declarator above keeps
      // it, while explicit rows produce the same value as omitted rows.
      record_binding.type = ast::without_cv(record_binding.type);
    }
    if (!*resolved) return failure(unsupported_local_declarator, at);
    std::vector<ast::Child> vars;
    const auto first_declarator = pos;
    while (true) {
      const u32 first = pos == first_declarator ? at : pos;
      auto type = in.canonical(**resolved);
      const auto declarator = pos;
      const auto group = grouped_function_pointer(tokens, pos, true);
      const auto compatibility = statics ? statics->compatibility : ast::Compatibility::spec;
      if (group) {
        // N3096 §§6.2.1/7, 6.7.6.1, 6.7.6.3. Parse the complete
        // signature before binding the local name. The grouped star
        // qualifies the slot, independently of the function result.
        if (tagged || storage != eof || scope.switch_entry || !group->name)
          return failure(unsupported_local_declarator, declarator);
        if (group->restricted) return failure(unsupported_local_declarator, *group->restricted);
        // N3096 §§6.2.1, 6.7.6.2–3. Check the outer bound before
        // adjustment. Earlier prototype names hide block constants.
        const auto first_formal = locals.size();
        std::vector<std::pair<ast::NameId, std::optional<Binding>>> saved;
        std::size_t introduced = 0;
        const auto resolve_rows = [&](ast::QualType element, std::span<const ParameterArray> dimensions,
                                      std::span<const ParameterDeclaration> earlier, ParameterRowForm form)
            -> std::expected<ast::QualType, PrototypeError> {
          const auto& outer = dimensions.front();
          const auto reject = [](u32 at) {
            return std::unexpected(PrototypeError{at, PrototypeProblem::unsupported_array_bound, {}});
          };
          if (form != ParameterRowForm::adjusted || dimensions.size() != 1) return reject(outer.open);
          if (outer.bound_token == outer.close) return element;
          // Keep the adjusted parameter type available for sizeof.
          // These temporary slots never enter the enclosing function ABI.
          for (; introduced < earlier.size(); ++introduced) {
            const auto& formal = earlier[introduced];
            if (!formal.name) continue;
            const auto at = *formal.name - begin;
            const auto name = name_at(at);
            saved.emplace_back(name, binding(name));
            slots.insert_or_assign(name, Binding{at, u32(locals.size())});
            locals.push_back({name, formal.object_type, ast::EntityId::none, ast::NodeId::none,
                              sema::local_flag::parameter});
          }
          auto cursor = outer.bound_token - begin;
          const auto layout = sema::Types(in, target).fixed_scalar_placement(element);
          if (!layout) return reject(outer.bound_token);
          const auto count = block_extent(cursor, layout->size);
          if (!count) return reject(count.error().token);
          if (begin + cursor != outer.close) return reject(begin + cursor);
          return element;
        };
        const auto signature = parse_direct_prototype(in, type, compatibility, tokens.subspan(group->prototype_open),
                                                      begin + group->prototype_open, visible_typedef,
                                                      ResolveParameterRows{resolve_rows});
        restore_bindings(saved);
        locals.resize(first_formal);
        if (!signature) {
          return std::unexpected(std::visit([](const auto& error) {
            IntReturnBodyError result{error.token, unsupported_local_declarator};
            if constexpr (requires { error.prior_token; }) result.prior_token = error.prior_token;
            return result;
          }, signature.error()));
        }
        if (!supported_callback_declaration(in, signature->function_type))
          return failure(unsupported_local_declarator, group->prototype_open);
        pos = signature->next_token - begin;
        if (kind(pos) != equal && kind(pos) != semi && kind(pos) != comma)
          return failure(unsupported_local_declarator, pos);
        type = ast::pointer_to(in, signature->function_type, group->qualifiers);
      }
      const auto base = type;
      // N3096 §§6.7.2.2, 6.7.8, 6.7.10. The typedef identifies the
      // enum, not its compatible integer. Keep it on the automatic slot
      // and use the same scalar initializer as for an enum member.
      // Without an initializer, ordinary automatic storage below records
      // an indeterminate value until the program assigns the object.
      const bool enumeration = in.types.is<ast::TEnum>(base);
      // N3096 §§6.2.4, 6.7.8, 6.7.10. Keep the signature and the slot's
      // qualification through automatic initialization.
      const bool callback = callback_object(base);
      if (callback && ((storage != eof && !is_static) || scope.switch_entry || sema::Types::is_volatile(base) ||
                       (is_static && kind(pos + 1) == l_square) ||
                       (!group && (kind(pos) != identifier ||
                                   (kind(pos + 1) != equal && kind(pos + 1) != l_square &&
                                    kind(pos + 1) != semi && kind(pos + 1) != comma)))))
        return failure(unsupported_local_declarator, pos);
      if (enumeration && (storage != eof || sema::Types::is_volatile(base) || !scalar_enum(base) ||
                          kind(pos) != identifier ||
                          (kind(pos + 1) != equal && kind(pos + 1) != semi && kind(pos + 1) != comma)))
        return failure(unsupported_local_declarator, pos);
      if (!group && !pointer_declarator(in, type, tokens, pos, RowPointers::bind, tagged ? 1u : max_pointer_depth))
        return failure(unsupported_local_declarator, pos);
      if (tagged && kind(pos) != identifier) return failure(unsupported_local_declarator, pos);
      // N3096 §§6.7, 6.7.6. In struct S *p, a, *q only a needs a
      // complete type and consumes space in the aggregate storage budget.
      // N3096 §§6.2.4, 6.7.10. Automatic copy and list initializers run
      // on each entry. A static list supplies the image before startup.
      const bool record_array = tagged && type == base && kind(pos + 1) == l_square;
      const bool record_init = tagged && type == base && kind(pos + 1) == equal;
      const bool literal_copy = record_init && scope.literal_storage && kind(pos + 2) == l_paren;
      const bool record_copy = literal_copy || (record_init && (kind(pos + 2) == identifier || kind(pos + 2) == star));
      const bool record_list = record_init && kind(pos + 2) == l_brace;
      // N3096 §§6.2.5, 6.7.10. The positional view exposes exactly
      // the first member. Storage still uses the complete union layout.
      // N3096 §§6.2.1, 6.2.2, 6.7.8. A typedef or block extern
      // publishes an ordinary binding without allocating a local.
      // Start with complete linked objects of a visible named type.
      const bool record_declaration = tagged && (storage == kw_typedef || storage == kw_extern);
      if (tagged && storage == kw_extern && (!tagged->align || kind(pos + 1) == equal))
        return failure(unsupported_local_declarator, pos);
      if (record_declaration && (type != base || kind(pos + 1) == l_square))
        return failure(unsupported_local_declarator, pos);
      if (tagged && tagged->union_ && type == base && !record_declaration) {
        if (!tagged->align) return failure(incomplete_local_union, pos);
        // N3096 §6.7.10. A compatible union expression initializes
        // the whole object. Only a list selects a member here.
        // N3096 §§6.5.2.3/6, 6.7.10. An uninitialized automatic
        // union has one indeterminate storage slot. A later field
        // store selects the representation without zeroing the rest.
        const bool bare = !is_static && !record_array && (kind(pos + 1) == semi || kind(pos + 1) == comma);
        if (!bare && !record_list && !record_copy) return failure(unsupported_local_declarator, pos);
        if (record_list && (tagged->members.size() != 1 ||
            (kind(pos + 3) != period && (tagged->members.front().bit_width || !simple_integer_record(*tagged)))))
          return failure(unsupported_local_initializer, pos + 2);
      }
      if (tagged && is_static && !record_array && (!record_list || tagless))
        return failure(unsupported_local_declarator, pos);
      if (tagged && type == base && !record_declaration) {
        const bool initialized = record_copy || record_list || record_array;
        // N3096 §§6.2.4, 6.7.10. Both spellings use the same
        // indeterminate automatic slot when the initializer is absent.
        if (returns_record_pointer ||
            (ast::cv_of(base) != ast::Cv::none && !(initialized && ast::cv_of(base) == ast::Cv::const_)))
          return failure(unsupported_local_declarator, alias ? first : pos);
        if (!tagged->align) return failure(incomplete_local_struct, pos);
        if (tagged->flexible && (record_array || (record_list && (is_static || !simple_integer_record(*tagged)))))
          return failure(unsupported_local_declarator, pos);
        if (!record_array) {
          if (is_static) {
            if (tagged->members.empty()) return failure(unsupported_local_declarator, pos);
            // N3096 §§6.2.4, 6.7.10. A designated union checks the
            // selected field in record_initializer, independently of
            // the first field. Charge the complete image in either case.
            if ((!tagged->union_ && !std::ranges::all_of(tagged->members, ordinary_static_field)) ||
                !charge_static_records(*tagged, 1))
              return failure(unsupported_local_initializer, pos);
          } else if (!charge_records(*tagged, 1)) {
            return failure(local_struct_storage_limit, pos);
          }
        }
      }
      const auto outer = type;
      const auto site = group ? group->name : object_name(in, type, tokens, pos);
      if (!site) return failure(unsupported_local_declarator, pos);
      if (type != outer && kind(pos + 1) == l_square) {
        // N3096 §§6.7.6.1–2. In (*p)[n] only the grouped stars
        // wrap the completed row. In *p[n] the array owns pointer slots.
        sema::Types types(in, target);
        if (!admitted_integer_object(in, types.innermost_array_element(outer)))
          return failure(unsupported_local_declarator, pos + 1);
        const auto layout = types.fixed_scalar_placement(outer);
        if (!layout) return failure(unsupported_local_declarator, pos + 1);
        auto suffix = pos + 1;
        const auto row = fixed_rows(outer, suffix, layout->size, types.array_rank(outer));
        if (!row) return std::unexpected(row.error());
        pos = suffix - 1;
        type = bind_row_pointer(in, type, *row);
      }
      const bool pointer = tagged ? ast::is_pointer(in, type)
                           : storage == eof ? admitted_local_pointer(in, type) : admitted_call_pointer(in, type);
      if (type != base && !pointer) return failure(unsupported_local_declarator, declarator);
      const auto name_token = *site;
      const auto name = name_at(name_token);
      const auto prior = binding(name);
      const bool same_scope = prior && prior->at >= scope.first;
      // N3096 §§6.2.2/4–5, 6.7.6.3p15. In int f(void), *g(), (*p)()
      // the first two names declare functions. Only p has a local slot.
      if (!group && !tagged && kind(pos) == identifier && kind(pos + 1) == l_paren &&
          (storage == eof || storage == kw_extern)) {
        const auto integer = ast::builtin(in, ast::Builtin::int_);
        if (type != integer && type != ast::pointer_to(in, integer))
          return failure(unsupported_local_declarator, name_token);
        const auto open = pos + 1;
        if (kind(open + 1) != r_paren && !(kind(open + 1) == kw_void && kind(open + 2) == r_paren))
          return failure(unsupported_local_declarator, name_token);
        const auto signature = parse_direct_prototype(in, type, compatibility, tokens.subspan(open),
                                                      begin + open, visible_typedef);
        if (!signature) return failure(unsupported_local_declarator, name_token);
        pos = signature->next_token - begin;
        if (kind(pos) != semi && kind(pos) != comma) return failure(unsupported_local_declarator, pos);
        const auto* decl = lookup(name);
        if (same_scope && !decl) return failure(duplicate_local_name, name_token);
        // A hidden declaration cannot confer internal linkage. An
        // external function still denotes the same linked entity.
        if (!decl && prior) {
          const auto* outer_function = file_function(name);
          if (outer_function && outer_function->linkage == ast::Linkage::external)
            decl = outer_function;
        }
        if (!decl && statics && statics->declare_function)
          decl = (*statics->declare_function)(name, signature->function_type, begin + name_token);
        if (!decl || !in.same_type(decl->type, signature->function_type))
          return failure(unsupported_local_declarator, name_token);
        if (!same_scope) {
          if (scope.nested) scope.previous.emplace_back(name, prior);
          slots.insert_or_assign(name, Binding{name_token, decl});
        }
        if (kind(pos++) == semi) break;
        continue;
      }
      if (storage == kw_typedef || storage == kw_extern) {
        const bool is_extern = storage == kw_extern;
        sema::Types types(in, target);
        if (types.is_array(type)) {
          if (is_extern && !admitted_array_element(in, types.innermost_array_element(type)))
            return failure(unsupported_local_declarator, name_token);
        } else if (!pointer && !record_declaration && !admitted_integer_object(in, type)) {
          return failure(unsupported_local_declarator, name_token);
        }
        // Scope begins after the entire declarator. Evaluate a bound
        // with the previous binding, then publish before the next comma.
        const auto open = pos + 1;
        const bool omitted = kind(open) == l_square && kind(open + 1) == r_square;
        if (kind(open) == l_square) {
          const auto rank = types.array_rank(type);
          if (rank >= max_fixed_array_rank || (omitted && !is_extern) ||
              (rank ? !admitted_integer_object(in, types.innermost_array_element(type))
                    : !admitted_array_element(in, type)))
            return failure(unsupported_local_declarator, open);
          const auto layout = types.fixed_scalar_placement(type);
          if (!layout) return failure(unsupported_local_declarator, open);
          auto suffix = omitted ? open + 2 : open;
          const auto array = fixed_rows(type, suffix, layout->size, rank + unsigned(omitted));
          if (!array) {
            // N3096 §§6.7.6.2, 6.8.6.1/1. An integer parameter bound
            // makes the typedef variably modified even without a VLA
            // object. Recover its scope for jump diagnostics only. The
            // opaque binding hides outer names and never reaches IR.
            if (is_extern || same_scope || kind(open + 1) != identifier || kind(open + 2) != r_square ||
                kind(open + 3) != semi)
              return std::unexpected(array.error());
            const auto bound = find_local(name_at(open + 1));
            if (!bound || !(locals[*bound].flags & sema::local_flag::parameter) ||
                !admitted_integer_object(in, locals[*bound].type))
              return std::unexpected(array.error());
            if (!unsupported_vm_bound) unsupported_vm_bound = open + 1;
            path.back().last_vm = name_token;
            if (scope.nested) scope.previous.emplace_back(name, prior);
            slots.insert_or_assign(name, Binding{name_token, std::monostate{}});
            pos = open + 4;
            break;
          }
          type = omitted ? types.array_unknown(*array) : *array;
          pos = suffix - 1;
        }
        std::optional<ast::DeclRef> object;
        if (is_extern) {
          // N3096 §§6.2.2/4, 6.2.7. Inherit visible linkage. Otherwise
          // introduce an external object with only block visibility.
          if (prior && !std::holds_alternative<ast::DeclRef>(prior->value))
            return failure(same_scope ? duplicate_local_name : unsupported_local_declarator, name_token);
          object = visible_linked_object(name);
          // Only a visible complete declaration can supply a missing
          // outer bound. Compare the full inner type, including cv.
          if (omitted) {
            if (!object || !types.differs_only_by_missing_array_bound(type, object->info.type) ||
                types.rec(object->info.type).bound_value == ast::ConstId::none)
              return failure(unsupported_local_declarator, open);
            type = object->info.type;
          }
          if (!object && statics && statics->declare_extern) {
            if (kind(pos + 1) != comma && kind(pos + 1) != semi)
              return failure(unsupported_local_declarator, pos + 1);
            object = (*statics->declare_extern)(name, type, begin + name_token);
          }
          if (!object || !in.same_type(object->info.type, type))
            return failure(unsupported_local_declarator, name_token);
        } else if (same_scope) {
          // N3096 §§6.7/3, 6.7.8. A repeated non-VM typedef must
          // designate the same qualified type.
          const auto* previous = std::get_if<ast::QualType>(&prior->value);
          if (!previous || !in.same_type(*previous, type)) return failure(duplicate_local_name, name_token);
        }
        if (!same_scope) {
          if (scope.nested) scope.previous.emplace_back(name, prior);
          slots.insert_or_assign(name, object ? Binding{name_token, *object} : Binding{name_token, type});
        }
        if (kind(++pos) == semi) {
          ++pos;
          break;
        }
        if (kind(pos) != comma) return failure(unsupported_local_declarator, pos);
        ++pos;
        continue;
      }
      if (same_scope) {
        auto error = failure(duplicate_local_name, name_token);
        const auto* slot = std::get_if<u32>(&prior->value);
        if (tagged || (slot && (record_pointer(in, locals[*slot].type) ||
                               in.types.is<ast::TClass>(in.canonical(locals[*slot].type))))) {
          if (prior->at) error.error().prior_token = begin + prior->at;
          else if (slot) error.error().prior_token = prototype.parameters[*slot].name;
        }
        return error;
      }
      if (!group) ++pos;
      if (tagged && !record_copy && !record_list && !record_array && kind(pos) != semi && kind(pos) != comma &&
          !(kind(pos) == equal && record_pointer(in, type)))
        return failure(unsupported_local_declarator, pos);
      // N3096 §§6.7.3, 6.7.8. A complete array synonym supplies
      // the same element and extent as a written fixed declarator.
      std::optional<ast::u64> alias_bound;
      if (group && kind(name_token + 1) == l_square) {
        // N3096 §§6.7.6.1–3. The bound in (*slots[n])(T) precedes
        // the name's scope. Check it like any other automatic extent.
        auto suffix = name_token + 1;
        const auto layout = sema::Types(in, target).fixed_scalar_placement(type);
        if (!layout) return failure(unsupported_local_declarator, suffix);
        const auto table = fixed_rows(type, suffix, layout->size, 0);
        if (!table) return std::unexpected(table.error());
        if (suffix + 1 != group->prototype_open) return failure(unsupported_local_declarator, suffix);
        type = *table;
      }
      if (ast::is_array(in, type)) {
        const sema::Types types(in, target);
        if (kind(pos) == l_square) {
          if (!admitted_integer_object(in, types.innermost_array_element(type)))
            return failure(unsupported_local_declarator, pos);
        } else {
          const auto shape = types.rec(type);
          alias_bound = shape.bound;
          type = shape.inner;
        }
      }
      const bool array = alias_bound || kind(pos) == l_square;
      // N3096 §§6.3.2.1, 6.7.10. Decay adds a pointer level for
      // either storage duration. Each clause converts to one scalar.
      const auto leaf = array ? sema::Types(in, target).innermost_array_element(type) : type;
      // N3096 §§6.3.2.1, 6.7.3. Keep the qualified slot for every
      // access, including initialization. Only the value loses cv.
      const bool volatile_integer = !array && !is_static && kind(pos) == equal &&
          sema::Types::is_volatile(type) && admitted_integer_value(in, ast::without_cv(type));
      if (!tagged && !enumeration && !callback && !volatile_integer && !(pointer && !array) &&
          !(array ? admitted_array_element(in, leaf) : admitted_scalar_object(in, type)))
        return failure(unsupported_local_declarator, array ? pos : at);
      // Scope starts after the declarator (N3096 §6.2.1/7). An automatic
      // scalar already has storage for &name. Reads remain unsupported here.
      const u32 index = u32(locals.size());
      const auto before = remaining_elements;
      if (scope.nested) scope.previous.emplace_back(name, prior);
      if (!array) slots.insert_or_assign(name, Binding{name_token, index});
      locals.push_back({name, type, ast::EntityId::none, ast::NodeId::none, 0});
      if (record_list) ++pos;  // Skip the assignment token.
      // N3096 §§6.2.4, 6.5.2.5, 6.7.10. The destination conversion
      // can read a member or retain an address. Both use the same
      // block-entry storage, independent of the destination type.
      // Member expressions still occur in the enclosing initializer.
      // Retain its restriction on reads of the just-declared object.
      const auto record_operand = [&](u32 tag, u32 brace, bool persistent) {
        return literal_record(tag, brace, name, persistent);
      };
      LiteralStorage pending{record_operand, persistent_integer};
      const auto init = record_list ? record_initializer(name, *tagged, pos, is_static)
                      : record_array ? record_array_initializer(index, name_token, pos, *tagged, is_static)
                      : array ? array_initializer(name, locals[index].type, index, name_token, pos, is_static, alias_bound)
                              : scalar_initializer(name, type, pos, is_static, scope.literal_storage ? &pending : nullptr,
                                                   assigned_reads);
      if (!init) return std::unexpected(init.error());
      if (kind(pos) != semi && kind(pos) != comma) return failure(expected_semicolon, pos);
      auto& local = locals[index];
      // N3096 §§6.3.2.1, 6.7.3, 6.7.10. The initializer supplies
      // an unqualified structure value. Keep the declared qualification
      // on the object for later member access, address and assignment.
      if (!record_list) local.type = init->type;
      if (is_static) {
        // N3096 §6.2.4/3. Initialization precedes program startup. There
        // is no initializer expression or guard to run at block entry.
        local.entity = statics->bind(name, local.type, index, begin + name_token);
        local.decl = builder.add(ast::StaticVar{index, {}, init->constant, ast::EntityId::none, false},
                                 pos + 1 - name_token);
        vars.push_back({local.decl, name_token - at});
      } else {
        // N3096 §6.7.10/11. Omitting an initializer leaves automatic
        // storage indeterminate, even on a later entry to the same block.
        // N3096 §§6.2.4, 6.8.4.2. A direct jump may skip even an
        // explicit initializer. Only fixed-size objects are admitted.
        path.back().last_object = index + 1;
        if (scope.switch_entry) {
          local.flags |= ast::local_flag::bypass_indeterminate;
          const auto cost = array ? before - remaining_elements : 1u;
          active_elements += cost;
          scope.automatic_elements += cost;
        }
        ast::Child initializer;
        if (init->node == ast::NodeId::none) local.flags |= ast::local_flag::indeterminate;
        else initializer = {init->node, init->at - first};
        local.decl = builder.add(ast::LocalVar{index, initializer, ast::EntityId::none}, pos + 1 - first);
        vars.push_back({local.decl, first - at});
      }
      // Publish before the next declarator reserves its own local index.
      if (const auto stored = publish_literals(scope, pending, name_token); !stored)
        return std::unexpected(stored.error());
      if (kind(pos++) == semi) break;
    }
    return success(std::pair{builder.add(ast::DeclStmt{builder.list(vars)}, pos - at), pos});
  };

  const auto expression_end = [&](u32 at) -> std::expected<u32, IntReturnBodyError> {
    // Keep initializer braces inside the operand. The expression
    // parser owns diagnostics for the literal and its initializer.
    u32 braces = 0;
    while (kind(at) != semi) {
      if (kind(at) == eof) return failure(expected_semicolon, at);
      if (kind(at) == l_brace) ++braces;
      if (kind(at) == r_brace) {
        if (!braces) return failure(expected_semicolon, at);
        --braces;
      }
      ++at;
    }
    return at;
  };
  const auto return_end = [&](u32 at) -> std::expected<u32, IntReturnBodyError> {
    // A void return cannot carry even a void expression (N3096 §6.8.6.4/1).
    if (returns_void && kind(at + 1) != semi) return failure(value_in_void_return, at + 1);
    if (!returns_void && kind(at + 1) == semi)
      return failure(returns_record_pointer ? missing_record_pointer_return_value : missing_return_value, at + 1);
    return expression_end(at + 1);
  };
  const auto build_return = [&](u32 at, u32 semicolon_at, bool allow_assigned_reads, LiteralStorage* literals)
      -> std::expected<ast::NodeId, IntReturnBodyError> {
    if (returns_void) return success(builder.add(ast::Return{}, 2));
    const u32 expression_at = at + 1;
    // N3096 §§6.3.2.3, 6.8.6.4. Let the ordinary pointer conversion
    // check null constants and preserve their written type and site.
    const bool literal = expression_at + 1 == semicolon_at &&
                         (kind(expression_at) == int_lit || kind(expression_at) == kw_nullptr);
    // N3096 §§6.5.4, 6.8.6.4. A cast call supplies a complete return
    // expression. Leave its type-name and operand to expression analysis.
    // A file-scope record has static storage duration. Its address
    // undergoes the same return conversion as any other pointer.
    const bool global_address = kind(expression_at) == amp && expression_at + 2 == semicolon_at &&
        kind(expression_at + 1) == identifier && !slots.contains(name_at(expression_at + 1)) &&
        file_object(name_at(expression_at + 1));
    if (returns_record_pointer && !literal && !global_address && kind(expression_at) != l_paren) {
      // N3096 §§6.3.2.1/2, 6.8.6.4/3. A named parameter or
      // initialized local loses only its outer qualifiers on read.
      if (kind(expression_at) != identifier) return failure(unsupported_record_pointer_return_operand, expression_at);
      if (expression_at + 1 != semicolon_at) return failure(unsupported_record_pointer_return_operand, expression_at + 1);
      const auto name = name_at(expression_at);
      const auto slot = find_local(name);
      if (!slot) {
        bool known = slots.contains(name) || file_object(name) || lookup(name) || visible_typedef(begin + expression_at);
        if (!known && lookup_enumerator) {
          known = (*lookup_enumerator)(name, begin + expression_at).has_value();
        }
        return failure(known ? unsupported_record_pointer_return_operand : undeclared_record_pointer_return_operand,
                       expression_at);
      }
      const auto object = locals[*slot].type;
      if (!record_pointer(in, object) || !readable_automatic(locals[*slot]))
        return failure(unsupported_record_pointer_return_operand, expression_at);
      // N3096 §§6.5.16.1, 6.8.6.4. A return converts as for
      // initialization. In particular the referent may gain const
      // after the slot read. Keep the return-specific error site.
      auto calls = call_context();
      calls.destination = function.ret;
      const auto value = analyze_int_expression(in, builder, target, region, begin + expression_at,
                                                begin + semicolon_at, ResolveIntLocal{resolve}, &calls);
      if (!value) return failure(incompatible_record_pointer_return_operand, expression_at);
      return success(builder.add(ast::Return{{value->node, 1}}, semicolon_at + 1 - at));
    }
    if (kind(expression_at) == star && expression_at + 1 == semicolon_at)
      return failure(missing_indirection_operand, semicolon_at);
    // Return converts as for assignment (N3096 §6.8.6.4/3, N3220 §6.8.7.5/3).
    // A matching pointer call is already a prvalue of the destination type.
    // N3096 §§6.3.1.3, 6.8.6.4. Enumerator lookup yields the integer
    // operand. Convert to the nominal result as for an enum field store.
    auto calls = call_context();
    calls.pending_literals = literals;
    if (allow_assigned_reads) calls.assigned_slot.emplace(assigned_slot);
    // A returned direct call checks enum formals against the same
    // visible prototype group as a discarded call (N3096 §6.5.2.2).
    if (enum_call) calls.enum_call.emplace(*enum_call);
    calls.destination = function.ret;
    const auto value = analyze_int_expression(in, builder, target, region, begin + expression_at, begin + semicolon_at,
                                              ResolveIntLocal{resolve}, &calls, ExpressionUse::returned_value);
    if (!value) {
      if (returns_record_pointer && value.error().token == begin + expression_at &&
          value.error().problem == IntExpressionProblem::record_store_value)
        return failure(unsupported_record_pointer_return_operand, expression_at);
      // Preserve the specific diagnostics for a single named operand.
      if (kind(expression_at) == star && kind(expression_at + 1) == identifier && expression_at + 2 == semicolon_at &&
          value.error().problem == IntExpressionProblem::unsupported_identifier_operand) {
        const auto name = name_at(expression_at + 1);
        const auto slot = find_local(name);
        // N3096 §6.3.2.1/3. An array decays before unary *. An
        // unsupported element type does not make its address invalid.
        if (slot ? !ast::is_pointer(in, locals[*slot].type) && !ast::is_array(in, locals[*slot].type)
                 : file_object(name))
          return failure(indirection_requires_pointer, expression_at);
        return failure(unsupported_indirection, expression_at + 1);
      }
      return std::unexpected(expression_error(value.error()));
    }
    return success(builder.add(ast::Return{{value->node, 1}}, semicolon_at + 1 - at));
  };

  using ParsedNode = std::expected<std::pair<ast::NodeId, u32>, IntReturnBodyError>;
  const auto step_token = [](lex::Tk token) { return token == plusplus || token == minusminus; };
  const auto expression_start = [&](lex::Tk token) {
    return token == identifier || step_token(token) || token == l_paren || token == star || token == amp ||
           token == kw__Generic || token == kw___extension__ || token == kw_sizeof || token == kw_alignof || token == int_lit || token == char_lit ||
           token == string_lit || token == kw_true || token == kw_false || token == kw_nullptr ||
           sema::arithmetic_prefix_operator(token);
  };
  enum class OperationSite { statement, for_clause, comma_operand };
  const auto operation_operand = [&](u32 at, u32 rhs_end, OperationSite site,
                                     std::optional<PointerStoreContext> store, LiteralStorage* literals)
      -> ParsedNode {
    const bool call_start = kind(at) == identifier && kind(at + 1) == l_paren;
    const bool prefix = step_token(kind(at));
    const u32 target_at = at + prefix;
    const u32 after = target_at + 1;
    const bool indexed = after < rhs_end && kind(after) == l_square;
    const bool grouped = kind(target_at) == l_paren || kind(target_at) == star || kind(target_at) == kw__Generic;
    if (prefix && !grouped && kind(target_at) != identifier && !(indexed && kind(target_at) == int_lit))
      return failure(expected_for_step_target, target_at);
    // N3096 §§6.2.1, 6.5.1, 6.8.3. Discarding the value does
    // not change lookup in a statement or a for clause.
    auto calls = call_context();
    calls.pending_literals = literals;
    // N3096 §§6.3.2.2, 6.8.3. Only a full call statement discards
    // the nominal enum result. Check this independently of the
    // flow facts used for uninitialized record pointer stores.
    const bool assignment_start = kind(at) == identifier &&
        (kind(at + 1) == equal || kind(at + 1) == arrow || kind(at + 1) == period);
    if (site == OperationSite::statement && (call_start || assignment_start) && enum_call)
      calls.enum_call.emplace(*enum_call);
    if (store) {
      calls.pointer_store.emplace(*store);
      if (store->assigned) calls.assigned_slot.emplace(*store->assigned);
    }
    const auto operand = analyze_comma_operand(in, builder, target, region, begin + at, begin + rhs_end,
                                               ResolveIntLocal{resolve}, calls, ExpressionUse::discarded_operation);
    if (operand) {
      const auto next = operand->next - begin;
      const auto& value = operand->expression;
      // Keep the true type on standalone calls for ABI lowering.
      if (value.direct_call() && site != OperationSite::comma_operand && next == rhs_end)
        return std::pair{value.node, next};
      return std::pair{discard_expression(in, builder, value), next};
    }

    // Preserve statement diagnostics for the outer designator only. Errors
    // in an index or a chained assignment belong to the nested expression.
    using E = IntExpressionProblem;
    const auto error = operand.error();
    if (call_start) return std::unexpected(expression_error(error));
    const auto token = error.token - begin;
    const bool named = !prefix && kind(at) == identifier && !indexed;
    const bool named_store = named && sema::assignment_operator(kind(after));
    if (named_store && token == target_at &&
        (error.problem == E::unresolved_identifier || error.problem == E::unsupported_identifier_operand))
      return failure(unsupported_while_assignment_target, target_at);
    if (error.problem == E::invalid_assignment_target && error.update_begin == begin + at) {
      if (indexed) return failure(unmodifiable_indexed_target, target_at + 1);
      if (named_store) return failure(unsupported_while_assignment_target, target_at);
      if (kind(token) != equal) return failure(unsupported_while_assignment_target, token);
    }
    if (error.problem == E::expected_expression && token > at && (token == rhs_end || kind(token) == comma) &&
        sema::assignment_operator(kind(token - 1)))
      return failure(missing_assignment_value, token);
    if (error.problem == E::unsupported_token && error.update_begin == begin + at)
      return failure(unexpected_for_step_tail, token);
    if (!grouped && error.problem == E::invalid_update_target && error.update_begin == begin + at &&
        (token == (prefix ? at : after) || (indexed && token > after && kind(token - 1) == r_square)))
      return indexed ? failure(unmodifiable_indexed_target, target_at + 1)
                     : failure(unsupported_for_step_target, target_at);
    if (error.problem == E::unresolved_identifier && token == target_at)
      return failure(unsupported_for_step_target, target_at);
    if (named && !named_store && !step_token(kind(after)) && token == after && error.problem == E::unsupported_token)
      return failure(expected_while_assignment, after);
    if (named_store && kind(after) != equal) {
      const auto rhs = after + 1;
      if (error.problem == E::unsupported_literal_type)
        return failure(unsupported_compound_assignment_operand, token);
      if (rhs_end >= rhs + 3 && kind(rhs) == star && kind(rhs + 1) == identifier && kind(rhs + 2) == plusplus) {
        if (error.problem == E::invalid_update_target && token == rhs + 2)
          return failure(unmodifiable_pointer_increment, token);
        if (error.problem == E::unsupported_identifier_operand && token == rhs + 1)
          return failure(indirection_requires_pointer, rhs);
      }
    }
    return std::unexpected(expression_error(error));
  };
  // N3096 §6.5.17, N3220 §6.5.18. Each comma sequences two discarded
  // operations within one full expression. Parse once, so commas nested
  // inside calls cannot split the chain or duplicate dependency recording.
  const auto operation = [&](u32 at, u32 end_at, OperationSite site,
                             std::optional<PointerStoreContext> store = std::nullopt, LiteralStorage* literals = nullptr)
      -> ParsedNode {
    auto parsed = operation_operand(at, end_at, site, store, literals);
    if (!parsed) return parsed;
    const ast::ExprInfo info{ast::builtin(in, ast::Builtin::void_), ast::ValueCategory::prvalue, 0};
    for (u32 count = 1; parsed->second < end_at; ++count) {
      // Bound the left spine for recursive consumers of the shared AST.
      if (count == 128) return failure(too_many_comma_operands, parsed->second);
      const auto right = parsed->second + 1;
      if (right == end_at || kind(right) == comma) return failure(missing_comma_operand, right);
      auto next = operation_operand(right, end_at, OperationSite::comma_operand, std::nullopt, literals);
      if (!next) return next;
      const auto chain = builder.add(ast::OrderedBinary{info, ast::OrderedOp::comma,
                                                       {parsed->first, 0}, {next->first, right - at}},
                                     next->second - at);
      *parsed = {chain, next->second};
    }
    return parsed;
  };
  const auto operation_statement = [&](u32 at, u32 semicolon, OperationSite site,
                                       std::optional<PointerStoreContext> store = std::nullopt, LiteralStorage* literals = nullptr)
      -> ParsedNode {
    auto value = operation(at, semicolon, site, store, literals);
    if (!value) return value;
    const auto statement = builder.add(ast::ExprStmt{{value->first, 0}}, semicolon + 1 - at);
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
  // N3096 §§6.8.2–4. A guard may run a cleanup call before returning.
  // Use this lookahead only for the first-store proof. The ordinary
  // statement parser validates and builds the call on the taken edge.
  const auto starts_returning_arm = [&](u32 at) {
    if (kind(at) != l_brace) return kind(at) == kw_return;
    if (kind(++at) == kw_return) return true;
    if (kind(at) != identifier || kind(at + 1) != l_paren) return false;
    const auto close = clause_end(at + 2);
    return kind(close) == r_paren && kind(close + 1) == semi && kind(close + 2) == kw_return;
  };
  const auto condition = [&](u32 condition_at, u32 close_paren, bool allow_assigned_reads, bool straight_if = false)
      -> std::expected<ast::NodeId, IntReturnBodyError> {
    // N3096 §§6.8.4.1, 6.8.5. Scalar conditions use ordinary names
    // regardless of the enclosing function's return type.
    auto calls = call_context();
    // N3096 §§6.3.2.1, 6.5.2.3. Field reads use the same proof
    // as stores, independently of what the controlled statement does.
    if (allow_assigned_reads) calls.assigned_slot.emplace(assigned_slot);
    // N3096 §§6.5.2.2, 6.5.9, 6.8.4–5. Prototype visibility does
    // not depend on whether control can leave the selected arm.
    if (enum_call) calls.enum_call.emplace(*enum_call);
    calls.returning_guard = straight_if && starts_returning_arm(close_paren + 1);
    const auto test = analyze_int_expression(in, builder, target, region, begin + condition_at, begin + close_paren,
                                             ResolveIntLocal{resolve}, &calls, ExpressionUse::scalar_condition);
    if (!test) return std::unexpected(expression_error(test.error()));
    return success(test->node);
  };

  // Bound recursive statement consumers as well as descent. The outer
  // function body is level zero and siblings do not consume depth.
  constexpr u32 max_nesting = 128;
  struct Selection {
    ast::QualType type;
    u32 entry_elements;
    std::unordered_map<ast::ConstId, u32> values;
    bool has_default = false;
  };
  struct Control {
    Selection* selection;
    bool in_loop;
  };
  // N3096 §§6.8.4–6. A switch can dispatch past a store. A goto into
  // a loop can bypass it even via a later label and the back edge.
  // Otherwise an unconditional store before the loop dominates the
  // body and tests. Never publish a loop store as unconditional.
  const auto allow_assigned_reads = [&](const Control* control) {
    if (!control) return true;
    if (control->selection || written_pointers.empty()) return false;
    if (!has_goto)
      has_goto = std::ranges::any_of(tokens, [](const auto& t) { return t.kind == kw_goto; });
    return !*has_goto;
  };
  const auto statement = [&](this auto&& parse, u32 at, u32 nesting, Control* enclosing, Scope* block = nullptr) -> ParsedNode {
    const auto token = kind(at);
    if (token == semi) return std::pair{builder.add(ast::ExprStmt{}, 1), at + 1};
    // N3096 §§6.8.1, 6.8.6.1. Resolve forward references after the body.
    const bool label = identifier_label(at);
    if (label || token == kw_goto) {
      const auto cost = path.size() + locals.size() + 1;
      if (cost > remaining_snapshots || labels.size() + jumps.size() >= 1024)
        return failure(label_budget_exceeded, at);
      remaining_snapshots -= u32(cost);
      if (!label) {
        if (kind(at + 1) != identifier) return failure(expected_goto_label, at + 1);
        if (kind(at + 2) != semi) return failure(expected_semicolon, at + 2);
        const auto name = name_at(at + 1);
        jumps.push_back({name, at + 1, path});
        return std::pair{builder.add(ast::Goto{name}, 3), at + 3};
      }
    }
    if (token == kw_break || token == kw_continue) {
      // N3096 §§6.8.6.2–3. A switch intercepts break but inherits the nearest
      // loop for continue. Shared lowering supplies its exit and continuation targets.
      const bool exits = token == kw_break;
      if (!enclosing || (!exits && !enclosing->in_loop)) return failure(exits ? misplaced_break : misplaced_continue, at);
      if (kind(at + 1) != semi) return failure(expected_semicolon, at + 1);
      const auto jump = exits ? builder.add(ast::Break{}, 2) : builder.add(ast::Continue{}, 2);
      return std::pair{jump, at + 2};
    }
    // Unconditional blocks add one scope frame per nesting level.
    // Branches and labels increase nesting without a matching frame.
    // A for initializer also owns a scope, so exclude loop and
    // switch contexts independently of the depth comparison.
    // A label preserves its enclosing block. Unbraced control
    // substatements have their own scope and receive no allocator.
    const auto record_operand = [&](u32 tag, u32 brace, bool persistent) {
      return literal_record(tag, brace, in.names.intern(""), persistent);
    };
    LiteralStorage pending{record_operand, persistent_integer};
    auto* literals = block && block->literal_storage ? &pending : nullptr;
    const bool straight = !enclosing && nesting == path.size();
    if (!label && expression_start(token)) {
      const auto semicolon = expression_end(at + 1);
      if (!semicolon) return std::unexpected(semicolon.error());
      std::optional<PointerStoreContext> store;
      if (int_body || returns_void) {
        // N3096 §§6.2.1, 6.2.4, 6.8.2. A conditional compound
        // dominates reads of its own locals after a direct store. Those
        // slots cannot escape the block. Never export a conditional
        // write to an outer binding. A bare branch has no block here.
        const bool local_path = !enclosing && block && !straight;
        store.emplace(&written_pointers, straight || local_path ? at : 0u,
                      local_path ? block->first_local : 0u);
        if (allow_assigned_reads(enclosing))
          store->assigned.emplace(assigned_slot);
      }
      auto result = operation_statement(at, *semicolon, OperationSite::statement, store, literals);
      if (!result) return result;
      if (literals) {
        if (const auto stored = publish_literals(*block, pending, at); !stored) return std::unexpected(stored.error());
      }
      return result;
    }
    if (token == kw_return) {
      ++returns_seen;
      const auto semicolon = return_end(at);
      if (!semicolon) return std::unexpected(semicolon.error());
      const auto result = build_return(at, *semicolon, allow_assigned_reads(enclosing), literals);
      if (!result) return std::unexpected(result.error());
      if (literals) {
        if (const auto stored = publish_literals(*block, pending, at); !stored) return std::unexpected(stored.error());
      }
      return std::pair{*result, *semicolon + 1};
    }
    if (token != l_brace && token != kw_if && token != kw_while && token != kw_for && token != kw_do &&
        token != kw_switch && token != kw_case && token != kw_default && !label)
      return failure(unsupported_statement, at);
    if (nesting > max_nesting || stack::deep()) return failure(statement_nesting_too_deep, at);

    // N3096 §§6.8.1, 6.8.4.2. A label belongs to the closest switch,
    // even within a loop. In a compound it can precede a declaration or }.
    if (label || token == kw_case || token == kw_default) {
      u32 pos = at + 1;
      ast::ConstId value = ast::ConstId::none;
      const bool is_case = token == kw_case;
      if (label) {
        const auto name = name_at(at);
        const auto prior = sema::find_label(labels, name);
        if (prior != labels.end()) {
          auto error = failure(duplicate_label, at);
          error.error().prior_token = begin + prior->at;
          return error;
        }
        labels.push_back({name, at, path});
        last_named_label = at;
      } else {
        auto* selection = enclosing ? enclosing->selection : nullptr;
        if (!selection) return failure(is_case ? misplaced_case : misplaced_default, at);
        const auto crossed = active_elements - selection->entry_elements;
        if (crossed > remaining_bypasses) return failure(case_entry_too_large, at);
        remaining_bypasses -= crossed;
        if (is_case) {
          // N3096 §6.8.4.2. Convert to the promoted controlling type.
          const auto converted = constant_prefix(pos, call_context(), unsupported_case_value,
                                                 expected_case_colon, selection->type);
          if (!converted) return std::unexpected(converted.error());
          value = *converted;
          const auto [prior, inserted] = selection->values.emplace(value, begin + at);
          if (!inserted) {
            auto error = failure(duplicate_case, at);
            error.error().prior_token = prior->second;
            return error;
          }
        } else if (std::exchange(selection->has_default, true)) {
          return failure(duplicate_default, at);
        }
      }
      if (kind(pos) != colon) return failure(expected_case_colon, pos);
      ++pos;
      ast::Child child;
      if (!block || kind(pos) != r_brace) {
        const auto item = block && starts_declaration(pos) ? declaration(pos, *block, allow_assigned_reads(enclosing))
                                                            : parse(pos, nesting + 1, enclosing, block);
        if (!item) return std::unexpected(item.error());
        child = {item->first, pos - at};
        pos = item->second;
      }
      const auto node = label ? builder.add(ast::Label{name_at(at), child}, pos - at)
                       : is_case ? builder.add(ast::Case{value, child}, pos - at)
                                 : builder.add(ast::Default{child}, pos - at);
      return std::pair{node, pos};
    }
    if (token == l_brace) {
      const bool outer = nesting == 0;
      path.push_back({at});
      Scope scope{outer ? 0u : at, !outer, {}, enclosing && enclosing->selection};
      // Each Compound owns its entry declarations. Switch dispatch
      // and loop re-entry need additional bypass accounting.
      const auto prior_returns = returns_seen;
      std::vector<ast::Child> literal_storage;
      if (!enclosing) scope.literal_storage = &literal_storage;
      scope.first_local = u32(locals.size());
      std::vector<ast::Child> children;
      if (outer && !predefined.empty())
        children.push_back({builder.add(ast::DeclStmt{builder.list(predefined)}, end - begin), 0});
      u32 next = at + 1;
      while (kind(next) != r_brace) {
        if (kind(next) == eof) return failure(expected_close_brace, next);
        const bool declares = starts_declaration(next);
        const auto item = declares ? declaration(next, scope, allow_assigned_reads(enclosing))
                                   : parse(next, nesting + 1, enclosing, &scope);
        if (!item) return std::unexpected(item.error());
        children.push_back({item->first, next - at});
        next = item->second;
      }
      // Early returns use the ordinary statement and lifetime paths.
      // Keep a final return until other non-fallthrough forms are verified.
      if (outer && (returns_record_pointer || returns_record)) {
        auto tail = children.empty() ? ast::NodeId::none : children.back().id;
        while (tail != ast::NodeId::none && ast::kind_of(tail) == ast::Nodes::index_of<ast::Label>())
          tail = builder.get<ast::Label>(tail).stmt.id;
        if (tail == ast::NodeId::none || ast::kind_of(tail) != ast::Nodes::index_of<ast::Return>())
          return failure(unsupported_statement, next);
      }
      if (!literal_storage.empty()) {
        // Every exit, including a return before the first written literal,
        // ends every block-entry lifetime. Budget fallthrough as well as
        // explicit returns before letting lowering expand the cleanups.
        const auto exits = 1 + (returns_seen - prior_returns);
        if (literal_storage.size() > remaining_snapshots / std::size_t(exits))
          return failure(body_too_large, next);
        remaining_snapshots -= u32(literal_storage.size()) * exits;
        children.insert(children.begin(), literal_storage.begin(), literal_storage.end());
      }
      // Bindings end at the closing brace. The shared Compound ends each
      // automatic object's lifetime on exit (N3096 §§6.2.1, 6.2.4/6, 6.8.2).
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
      Selection selection{ast::promoted(in, target, test->type, test->bit_width), active_elements, {}};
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
      path.push_back({at});
      Scope scope{at, true, {}, loop_context.selection != nullptr};
      const u32 init_at = at + 2;
      const auto initializer = [&]() -> ParsedNode {
        // N3096 §6.8.5/2, N3220 §6.8.6.1/2. C23 no longer restricts
        // the declaration to automatic objects.
        if (starts_declaration(init_at)) return declaration(init_at, scope, allow_assigned_reads(enclosing));
        const auto end_at = clause_end(init_at);
        if (kind(end_at) != semi) return failure(expected_for_header_semicolon, end_at);
        if (init_at == end_at) return success(std::pair{builder.add(ast::ExprStmt{}, 1), end_at + 1});
        return operation_statement(init_at, end_at, OperationSite::for_clause);
      }();
      if (!initializer) return std::unexpected(initializer.error());
      const u32 test_at = initializer->second;
      const u32 test_end = clause_end(test_at);
      if (kind(test_end) != semi) return failure(expected_for_header_semicolon, test_end);
      ast::Child truth, increment;
      if (test_at != test_end) {
        const auto test = condition(test_at, test_end, allow_assigned_reads(&loop_context));
        if (!test) return std::unexpected(test.error());
        truth = {*test, test_at - at};
      }
      const u32 step_at = test_end + 1;
      const u32 close = clause_end(step_at);
      if (kind(close) != r_paren) return failure(expected_for_close_paren, close);
      if (step_at != close) {
        const auto value = operation(step_at, close, OperationSite::for_clause);
        if (!value) return std::unexpected(value.error());
        increment = {value->first, step_at - at};
      }
      const auto body = parse(close + 1, nesting + 1, &loop_context);
      if (!body) return std::unexpected(body.error());
      leave_scope(scope);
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
    // A jump into a loop below a nested guard can reach it on a back edge.
    const auto test = condition(control + 2, close, allow_assigned_reads(looping ? &loop_context : enclosing),
                                straight && token == kw_if);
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
  for (const auto& jump : jumps) {
    const auto target = sema::find_label(labels, jump.name);
    if (target == labels.end()) return failure(undefined_label, jump.at);
    // N3096 §§6.2.4/6, 6.8/3. A backwards jump across a declaration
    // in a surviving block reexecutes initialization without ending
    // storage. Only leave whole blocks until lowering models that case.
    for (std::size_t i = 0; i < target->path.size(); ++i) {
      const auto& entry = target->path[i];
      const bool shared = i < jump.path.size() && entry.block == jump.path[i].block;
      if (entry.last_vm && (!shared || entry.last_vm > jump.path[i].last_vm))
        return failure(goto_into_vm_scope, jump.at);
      if (!unsupported_vm_bound && (!shared || entry.last_object != jump.path[i].last_object))
        return failure(unsupported_label_transfer, jump.at);
    }
  }
  if (unsupported_vm_bound) return failure(unsupported_local_declarator, *unsupported_vm_bound);
  return builder.commit(ast::BodySema{.tree = body->first,
                                      .locals = builder.seq(std::span<const ast::LocalRec>(locals)),
                                      .expansions = builder.seq(std::span<const ast::ExpansionRec>{}),
                                      .dependent_calls = builder.seq(std::span<const u32>{}),
                                      .closures = builder.seq(std::span<const ast::ClosureDef>{}),
                                      .discardable_fallthrough = !returns_void && !hosted_main});
}

}  // namespace ycxx::c23
