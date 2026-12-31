// Feed shared preprocessing token fixtures directly to the C analyzer.
import std;
import ycxx.ast;
import ycxx.c23.direct_int_call;
import ycxx.c23.int_expression;
import ycxx.lex;
import ycxx.pp;
import ycxx.sema;
import ycxx.unit;

using namespace ycxx;
using c23::DirectIntCallProblem;
using c23::analyze_direct_int_call;
using unit::check;

int main() {
  ast::Interners in;
  ast::Builder builder(in);
  const auto& target = ast::x86_64_linux;
  const auto int_type = ast::builtin(in, ast::Builtin::int_);
  const auto long_type = ast::builtin(in, ast::Builtin::long_);
  const auto int_params = std::array{int_type, int_type};
  const auto fn_type = ast::function_type(in, int_type, int_params, {.linkage = ast::LangLinkage::c});
  const auto entity = in.entities.add<ast::EntityId>(ast::seed("callee"));
  const auto name = in.names.intern("callee");
  const ast::DeclSema decl{entity, fn_type, ast::DeclKind::function, ast::Linkage::external,
                          ast::Storage::none, ast::Access::none, 0, in.intern_seq(std::span<const ast::NodeId>{}),
                          ast::NodeId::none, ast::ConstId::none, ast::NodeId::none,
                          in.intern_seq(std::span<const ast::ParamSema>{}),
                          in.intern_seq(std::span<const ast::TemplateParamSema>{})};
  auto analyze = [&](const pp::Region& region, const ast::DeclSema& candidate,
                     std::optional<c23::ResolveIntLocal> resolve = std::nullopt) {
    // A leading return and trailing semicolon put the call inside a larger real region.
    return analyze_direct_int_call(in, builder, target, name, candidate, region, 1,
                                   ast::u32(region.tokens.size() - 2), resolve);
  };

  constexpr std::string_view source = "return callee(4, 0x7);";
  const auto pp_call = pp::preprocess(source, "call.c");
  check(pp_call.diags.empty(), "preprocess the direct call");
  const auto result = analyze(pp_call.region, decl);
  check(result.has_value(), "two literal int arguments match a resolved C prototype");
  if (!result) return unit::result("c23.direct_int_call");

  const ast::Red root(in.ast, builder.commit(*result), 1);
  const auto call = root.get<ast::Call>();
  check(root.width() == 6 && call.function == entity && call.builtin == ast::LibraryBuiltin::none &&
        call.info.type == int_type && call.info.category == ast::ValueCategory::prvalue,
        "build a direct call with the resolved identity, int result, and entire token range");
  const auto callee = in.ast.get<ast::ImplicitConversion>(call.callee.id);
  const auto designator = in.ast.get<ast::DeclRef>(callee.operand.id);
  check(call.callee.at == 0 && ast::pointee_of(in, callee.info.type) == fn_type &&
        callee.info.category == ast::ValueCategory::prvalue && callee.operand.at == 0 &&
        callee.conversion == ast::ConversionKind::function_to_pointer &&
        designator.info.type == fn_type && designator.entity == entity,
        "the named designator converts to a pointer to the same function at the name token");

  const auto arguments = in.ast.children(call.args);
  check(arguments.size() == 2, "preserve the two arguments");
  if (arguments.size() == 2) {
    const auto expected = std::array{4u, 7u};
    for (std::size_t i = 0; i < arguments.size(); ++i) {
      const auto& argument = arguments[i];
      const auto node = in.ast.get<ast::Literal>(argument.id);
      const auto spelling = i == 0 ? "4" : "0x7";
      check(argument.at == 2 + i * 2 && in.ast.width(argument.id) == 1 &&
            pp_call.region.locs[root.offset() + argument.at].offset == source.find(spelling),
            "the argument points to its single source token");
      check(node.info.type == int_type && node.info.category == ast::ValueCategory::prvalue &&
            node.value == ast::int_value(in, target, int_type, expected[i]), "keep each typed literal in argument order");
    }
  }

  // N3096 §§6.4.5, 6.3.2.1, 6.3.2.3, 6.5.2.2. Mirror the narrow cases
  // in sema's C++ string_literal_elements_and_decay. C adds const only
  // after decay when the destination pointer requires it.
  const auto char_type = ast::builtin(in, ast::Builtin::char_);
  const auto char_pointer = ast::pointer_to(in, char_type);
  const auto const_chars = ast::pointer_to(in, ast::with_cv(char_type, ast::Cv::const_));
  auto text_function = decl;
  const auto formals = std::array{char_pointer, const_chars, char_pointer, const_chars};
  text_function.type = ast::function_type(in, int_type, formals, {.linkage = ast::LangLinkage::c});
  constexpr std::string_view text_source = R"(return callee("Q", "", "A\0B", "\x41" "\000" "B");)";
  pp::DiskHost host;
  pp::Config config;
  config.standard = lex::SourceStandard::c23;
  config.target = &target;
  pp::Session session(host, config);
  const auto text_input = pp::preprocess(session, text_source, "text.c");
  const auto text_call = analyze(text_input.region, text_function);
  check(text_input.diags.empty() && text_call, "pass C strings to both char and const char pointer formals");
  if (text_call) {
    const ast::Red text_root(in.ast, builder.commit(*text_call), 1);
    const auto args = in.ast.children(text_root.get<ast::Call>().args);
    const std::array expected{std::vector<ast::u32>{'Q', 0}, std::vector<ast::u32>{0},
                              std::vector<ast::u32>{'A', 0, 'B', 0}, std::vector<ast::u32>{'A', 0, 'B', 0}};
    const std::array spellings{R"("Q")", R"("")", R"("A\0B")", R"("\x41")"};
    std::vector<ast::ConstId> constants;
    check(args.size() == expected.size() && text_root.width() == 12, "retain the full call and adjacent spellings");
    for (std::size_t i = 0; i < args.size() && i < expected.size(); ++i) {
      const auto width = i == 3 ? 3u : 1u;
      auto id = args[i].id;
      if (formals[i] == const_chars) {
        const auto qualify = in.ast.get<ast::ImplicitConversion>(id);
        check(qualify.conversion == ast::ConversionKind::qualification && qualify.info.type == const_chars &&
              qualify.operand.at == 0 && in.ast.width(id) == width, "add pointee const after C array decay");
        id = qualify.operand.id;
      }
      const auto decay = in.ast.get<ast::ImplicitConversion>(id);
      check(decay.conversion == ast::ConversionKind::array_to_pointer && decay.info.type == char_pointer &&
            decay.info.category == ast::ValueCategory::prvalue && decay.operand.at == 0 &&
            in.ast.width(id) == width && in.ast.width(decay.operand.id) == width &&
            text_input.region.site(text_root.offset() + args[i].at).offset == text_source.find(spellings[i]),
            spellings[i]);
      if (!in.ast.is<ast::Literal>(decay.operand.id)) continue;
      const auto literal = in.ast.get<ast::Literal>(decay.operand.id);
      const auto value = in.values.get<ast::VString>(literal.value);
      const auto array = in.types.get<ast::TArray>(literal.info.type);
      check(literal.info.category == ast::ValueCategory::lvalue && array.elem == char_type &&
            value.type == literal.info.type && array.bound != ast::ConstId::none &&
            ast::int_bits(in, array.bound) == ast::Bits128{expected[i].size(), 0} &&
            std::ranges::equal(in.seqs.elements(value.units), expected[i]), spellings[i]);
      constants.push_back(literal.value);
    }
    check(constants.size() == 4 && constants[2] == constants[3],
          "equivalent decoded sequences share a constant across different spellings and argument qualifiers");
  }

  const auto saved = in.names.intern("saved");
  const auto resolve = [&](ast::NameId operand) -> std::expected<ast::u32, c23::IntExpressionProblem> {
    if (operand == saved) return 3;
    return std::unexpected(c23::IntExpressionProblem::unresolved_identifier);
  };
  constexpr std::string_view with_object = "return callee(6, saved);";
  const auto pp_object = pp::preprocess(with_object, "call.c");
  const auto read_call = analyze(pp_object.region, decl, c23::ResolveIntLocal{resolve});
  check(read_call.has_value(), "resolve a plain int object alongside a literal");
  if (read_call) {
    const ast::Red read_root(in.ast, builder.commit(*read_call), 1);
    const auto read_args = in.ast.children(read_root.get<ast::Call>().args);
    check(read_args.size() == 2, "preserve both argument positions");
    if (read_args.size() == 2) {
      const auto literal = in.ast.get<ast::Literal>(read_args[0].id);
      const auto converted = in.ast.get<ast::ImplicitConversion>(read_args[1].id);
      const auto object = in.ast.get<ast::LocalRef>(converted.operand.id);
      check(literal.value == ast::int_value(in, target, int_type, 6), "keep the first literal argument");
      check(read_args[1].at == 4 && in.ast.width(read_args[1].id) == 1 && converted.operand.at == 0 &&
            pp_object.region.locs[read_root.offset() + read_args[1].at].offset == with_object.find("saved"),
            "the conversion and reference point to the written object token");
      check(converted.conversion == ast::ConversionKind::lvalue_to_rvalue && converted.info.type == int_type &&
            converted.info.category == ast::ValueCategory::prvalue && object.local == 3 &&
            object.info.category == ast::ValueCategory::lvalue && object.info.type == int_type,
            "convert the resolved int lvalue to an int argument value");
    }
  }
  // N3096 §§6.3.1.3, 6.5.2.2. Evaluate each expression in its own
  // arithmetic type before converting the completed argument to its formal.
  const auto uint_type = ast::builtin(in, ast::Builtin::unsigned_int);
  struct ArgumentCase {
    std::string_view expression;
    ast::QualType second;
  };
  for (const auto& [expression, second] : std::array{
           ArgumentCase{"callee(saved+3,7)", int_type}, ArgumentCase{"callee(4+3,7)", int_type},
           ArgumentCase{"callee(4,7u)", uint_type}, ArgumentCase{"callee(4,2147483648)", long_type}}) {
    const auto input = pp::preprocess(std::format("return {};", expression), "arguments.c");
    const auto parsed = analyze(input.region, decl, c23::ResolveIntLocal{resolve});
    check(input.diags.empty() && parsed, expression);
    if (!parsed) continue;
    const auto args = in.ast.children(in.ast.get<ast::Call>(builder.commit(*parsed)).args);
    check(args.size() == 2, expression);
    if (args.size() != 2) continue;
    if (second == int_type) {
      const auto sum = in.ast.get<ast::Binary>(args[0].id);
      check(args[0].at == 2 && args[1].at == 6 && in.ast.width(args[0].id) == 3 &&
            sum.op == ast::BinaryOp::add && sum.info.type == int_type, expression);
    } else {
      const auto converted = in.ast.get<ast::ImplicitConversion>(args[1].id);
      const auto literal = in.ast.get<ast::Literal>(converted.operand.id);
      check(args[1].at == 4 && converted.conversion == ast::ConversionKind::integral &&
            converted.info.type == int_type && literal.info.type == second, expression);
    }
  }

  auto typed = decl;
  const auto ulong_type = ast::builtin(in, ast::Builtin::unsigned_long);
  const auto ll_type = ast::builtin(in, ast::Builtin::long_long);
  const auto ull_type = ast::builtin(in, ast::Builtin::unsigned_long_long);
  const auto params = std::array{int_type, uint_type, long_type, ulong_type, ll_type, ull_type};
  typed.type = ast::function_type(in, long_type, params, {.linkage = ast::LangLinkage::c});
  const auto typed_input = pp::preprocess("return callee(1, 2, saved + 3u, 4, 5, 6);", "typed.c");
  const auto typed_call = analyze(typed_input.region, typed, c23::ResolveIntLocal{resolve});
  check(typed_input.diags.empty() && typed_call, "admit all six int and wider parameter types and a long result");
  if (typed_call) {
    const auto invocation = in.ast.get<ast::Call>(builder.commit(*typed_call));
    const auto args = in.ast.children(invocation.args);
    check(invocation.info.type == long_type && args.size() == params.size(), "retain the declared result and arity");
    if (args.size() == params.size()) {
      check(in.ast.is<ast::Literal>(args.front().id), "pass the matching int literal unchanged");
      for (std::size_t i = 1; i < args.size(); ++i) {
        const auto conversion = in.ast.get<ast::ImplicitConversion>(args[i].id);
        check(conversion.conversion == ast::ConversionKind::integral && conversion.info.type == params[i],
              "each argument converts to its corresponding parameter type");
        if (i == 2) {
          const auto sum = in.ast.get<ast::Binary>(conversion.operand.id);
          check(sum.op == ast::BinaryOp::add && sum.info.type == uint_type && args[i].at == 6 &&
                in.ast.width(args[i].id) == 3, "add in unsigned int before converting to long");
        }
      }
    }
  }

  // N3096 §§6.3.1.2–3 and 6.5.2.2. A prototype converts the completed
  // argument directly to its parameter type, with no default promotion.
  for (const auto kind : {ast::Builtin::char_, ast::Builtin::signed_char, ast::Builtin::unsigned_char,
                          ast::Builtin::short_, ast::Builtin::unsigned_short, ast::Builtin::bool_}) {
    const auto type = ast::builtin(in, kind);
    auto narrow = decl;
    narrow.type = ast::function_type(in, type, std::array{type}, {.linkage = ast::LangLinkage::c});
    const auto input = pp::preprocess(session, "return callee(4294967296ULL + 0);", "typed-narrow.c");
    const auto parsed = analyze(input.region, narrow);
    check(input.diags.empty() && parsed, "pass a full-width sum to a narrow fixed parameter");
    if (!parsed) continue;
    const auto invocation = in.ast.get<ast::Call>(builder.commit(*parsed));
    const auto args = in.ast.children(invocation.args);
    check(invocation.info.type == type && invocation.info.category == ast::ValueCategory::prvalue &&
          args.size() == 1 && args[0].at == 2 && in.ast.width(args[0].id) == 3,
          "a narrow call retains its declared result type and complete argument range");
    if (args.size() != 1) continue;
    const auto conversion = in.ast.get<ast::ImplicitConversion>(args[0].id);
    const auto sum = in.ast.get<ast::Binary>(conversion.operand.id);
    check(conversion.info.type == type && conversion.operand.at == 0 &&
          conversion.conversion == (kind == ast::Builtin::bool_ ? ast::ConversionKind::boolean
                                                               : ast::ConversionKind::integral) &&
          sum.info.type == ull_type && sum.op == ast::BinaryOp::add,
          "test all bits for Boolean conversion and narrow other integers after addition");
  }

  const auto pointer = ast::pointer_to(in, int_type);
  const auto const_pointer = ast::pointer_to(in, ast::with_cv(int_type, ast::Cv::const_));
  auto mixed = decl;
  mixed.type = ast::function_type(in, int_type, std::array{int_type, pointer, const_pointer, int_type},
                                 {.linkage = ast::LangLinkage::c});
  constexpr std::string_view address_source = "return callee(6, &saved, &saved, saved);";
  const auto addressed = pp::preprocess(address_source, "call.c");
  const auto mixed_call = analyze(addressed.region, mixed, c23::ResolveIntLocal{resolve});
  check(mixed_call.has_value(), "pass an initialized local's address to both writable and const pointer formals");
  if (mixed_call) {
    const ast::Red call_at(in.ast, builder.commit(*mixed_call), 1);
    const auto args = in.ast.children(call_at.get<ast::Call>().args);
    check(args.size() == 4 && call_at.width() == 12, "keep the complete source range and argument order");
    if (args.size() == 4) {
      const auto writable = in.ast.get<ast::Unary>(args[1].id);
      const auto qualify = in.ast.get<ast::ImplicitConversion>(args[2].id);
      const auto readonly = in.ast.get<ast::Unary>(qualify.operand.id);
      check(qualify.conversion == ast::ConversionKind::qualification && qualify.info.type == const_pointer &&
            qualify.operand.at == 0 && args[1].at == 4 && args[2].at == 7 &&
            in.ast.width(args[1].id) == 2 && in.ast.width(args[2].id) == 2,
            "add const to the pointed-to type at the second written ampersand");
      for (const auto arg : {writable, readonly}) {
        const auto local = in.ast.get<ast::LocalRef>(arg.operand.id);
        check(arg.op == ast::UnaryOp::address_of && arg.info.type == pointer &&
              arg.info.category == ast::ValueCategory::prvalue && arg.operand.at == 1 &&
              local.local == 3 && local.info.type == int_type && local.info.category == ast::ValueCategory::lvalue,
              "both addresses designate the original int slot without reading its value");
      }
      const auto last = in.ast.get<ast::ImplicitConversion>(args[3].id);
      check(args[3].at == 10 && last.conversion == ast::ConversionKind::lvalue_to_rvalue &&
            in.ast.get<ast::LocalRef>(last.operand.id).local == 3,
            "an adjacent int argument still reads the initialized value before the call");
    }
  }

  // N3096 §§6.3.2.3, 6.4.4.1, 6.4.4.5 and 6.5.2.2.
  const auto void_pointer = ast::pointer_to(in, ast::builtin(in, ast::Builtin::void_, ast::Cv::const_));
  const auto nullptr_type = ast::builtin(in, ast::Builtin::nullptr_t);
  sema::Types types(in, target);
  sema::Values values(in, types);
  const auto nullptr_value = values.null_pointer(nullptr_type);
  check(in.values.is<ast::VNullptr>(nullptr_value), "the shared value constructor interns nullptr");
  auto nullable = decl;
  nullable.type = ast::function_type(in, int_type, std::array{void_pointer, const_pointer, int_type},
                                    {.linkage = ast::LangLinkage::c});
  constexpr std::string_view null_source = "return callee(nullptr, nullptr, 7);";
  const auto null_input = pp::preprocess(session, null_source, "null-call.c");
  const auto null_call = analyze(null_input.region, nullable);
  check(null_input.diags.empty() && null_call, "nullptr can supply qualified void and ordinary pointer parameters");
  if (null_call) {
    const ast::Red call_at(in.ast, builder.commit(*null_call), 1);
    const auto args = in.ast.children(call_at.get<ast::Call>().args);
    check(args.size() == 3 && call_at.width() == 8, "keep both null arguments and the following ordinary int");
    if (args.size() == 3) {
      for (std::size_t i = 0; i < 2; ++i) {
        const auto& arg = args[i];
        const auto conversion = in.ast.get<ast::ImplicitConversion>(arg.id);
        const auto literal = in.ast.get<ast::Literal>(conversion.operand.id);
        const auto written = null_input.region.locs[call_at.offset() + arg.at].offset;
        check(conversion.conversion == ast::ConversionKind::null_pointer &&
              conversion.info.type == (i == 0 ? void_pointer : const_pointer) &&
              conversion.operand.at == 0 && literal.info.type == nullptr_type &&
              literal.info.category == ast::ValueCategory::prvalue && literal.value == nullptr_value &&
              in.ast.width(arg.id) == 1 && arg.at == 2 + i * 2 &&
              written == (i == 0 ? null_source.find("nullptr") : null_source.rfind("nullptr")),
              "convert the typed nullptr at each written token to its exact formal type");
      }
      check(in.ast.get<ast::Literal>(args[2].id).value == ast::int_value(in, target, int_type, 7),
            "the matching int argument retains its value");
    }
  }

  struct ZeroSuffix {
    std::string_view spelling;
    ast::Builtin type;
  };
  constexpr std::array suffixes{
      ZeroSuffix{"", ast::Builtin::int_}, ZeroSuffix{"u", ast::Builtin::unsigned_int},
      ZeroSuffix{"L", ast::Builtin::long_}, ZeroSuffix{"UL", ast::Builtin::unsigned_long},
      ZeroSuffix{"ll", ast::Builtin::long_long}, ZeroSuffix{"uLL", ast::Builtin::unsigned_long_long},
  };
  for (const auto digits : {"0", "0'0", "0b0'0", "0X0'0"}) {
    for (const auto [suffix, builtin] : suffixes) {
      const auto text = std::format("return callee({}{}, nullptr, 7);", digits, suffix);
      const auto input = pp::preprocess(session, text, "zero-call.c");
      const auto zero_call = analyze(input.region, nullable);
      check(input.diags.empty() && zero_call.has_value(), text);
      if (!zero_call) continue;
      const auto zero_root = builder.commit(*zero_call);
      const auto args = in.ast.children(in.ast.get<ast::Call>(zero_root).args);
      if (args.size() != 3) { check(false, text); continue; }
      const auto converted = in.ast.get<ast::ImplicitConversion>(args[0].id);
      const auto literal = in.ast.get<ast::Literal>(converted.operand.id);
      const auto type = ast::builtin(in, builtin);
      const auto null = in.ast.get<ast::ImplicitConversion>(args[1].id);
      check(converted.conversion == ast::ConversionKind::null_pointer && converted.info.type == void_pointer &&
            converted.operand.at == 0 && args[0].at == 2 && in.ast.width(args[0].id) == 1 &&
            input.region.locs[1 + args[0].at].offset == text.find(digits) &&
            literal.info.type == type && literal.value == ast::int_value(in, target, type, 0) &&
            in.ast.get<ast::Literal>(null.operand.id).value == nullptr_value,
            "preserve the ordinary zero literal's exact type, span and null conversion beside nullptr");
    }
  }

  auto no_params = decl;
  no_params.type = ast::function_type(in, int_type, {}, {.linkage = ast::LangLinkage::c});
  const auto empty = pp::preprocess("return callee();", "empty.c");
  const auto no_arguments = analyze(empty.region, no_params);
  check(no_arguments && builder.get<ast::Call>(*no_arguments).args.size == 0 &&
        builder.width(*no_arguments) == 3, "a C23 empty prototype admits a call with zero arguments");

  // #4007, N3096 §§6.5.2.2 and 6.7.2.2. Adapt cf64090eb to the
  // direct reader's existing transactional builder and fixed int slots.
  const auto chosen = in.names.intern("CHOSEN");
  const auto wide_name = in.names.intern("WIDE");
  const auto enum_value = ast::int_value(in, target, int_type, 13);
  const auto lookup = [&](ast::NameId operand, ast::u32) -> std::optional<c23::IntEnumerator> {
    if (operand == chosen) return c23::IntEnumerator{enum_value, int_type};
    if (operand == wide_name) return c23::IntEnumerator{ast::int_value(in, target, long_type, 13), long_type};
    return std::nullopt;
  };
  const auto enum_call = [&](const pp::Region& region) {
    return analyze_direct_int_call(in, builder, target, name, decl, region, 1,
                                   ast::u32(region.tokens.size() - 2), std::nullopt, c23::LookupIntEnumerator{lookup});
  };
  const auto drafts = builder.draft_count();
  for (const auto& [text, marker] : std::array{
           std::pair{"return callee(CHOSEN, 4.0);", "4.0"},
           std::pair{"return callee(CHOSEN, WIDE);", "WIDE"}}) {
    const auto tokens = pp::preprocess(session, text, "bad-enum-call.c");
    const auto failed = enum_call(tokens.region);
    check(tokens.diags.empty() && !failed && failed.error().problem == DirectIntCallProblem::unsupported_argument &&
          tokens.region.site(failed.error().token).offset == std::string_view(text).find(marker) &&
          builder.draft_count() == drafts, text);
  }
  const auto repaired = pp::preprocess(session, "return callee(CHOSEN, 4);", "bad-enum-call.c");
  const auto fixed = enum_call(repaired.region);
  check(repaired.diags.empty() && fixed, "the repaired call can commit after both rejected second arguments");
  if (fixed) {
    const auto node = builder.commit(*fixed);
    const auto args = in.ast.children(in.ast.get<ast::Call>(node).args);
    check(args.size() == 2 && args.front().at == 2 && in.ast.width(args.front().id) == 1 &&
          in.ast.is<ast::Literal>(args.front().id) && in.ast.get<ast::Literal>(args.front().id).value == enum_value,
          "the committed enumerator is a single typed constant at the original first argument");
  }

  auto reject = [&](std::string_view expression, const ast::DeclSema& candidate, DirectIntCallProblem problem,
                    ast::u32 relative, std::optional<c23::ResolveIntLocal> locals = std::nullopt) {
    const auto input = pp::preprocess(session, std::format("return {};", expression), "reject.c");
    const auto before = builder.draft_count();
    const auto rejected = analyze(input.region, candidate, locals);
    check(!rejected && rejected.error().problem == problem && rejected.error().token == 1 + relative, expression);
    check(builder.draft_count() == before, "a rejected call leaves the caller's builder untouched");
  };
  using enum DirectIntCallProblem;
  // N3096 §§6.3.2.1 and 6.5.1. The grouped designator retains
  // function type until the one conversion at the call boundary.
  for (const unsigned levels : {1u, 2u}) {
    const auto text = "return " + std::string(levels, '(') + "callee" + std::string(levels, ')') + "(4,7);";
    const auto input = pp::preprocess(session, text, "grouped.c");
    const auto grouped = analyze(input.region, decl);
    check(input.diags.empty() && grouped, text);
    if (!grouped) continue;
    const ast::Red node(in.ast, builder.commit(*grouped), 1);
    const auto invocation = node.get<ast::Call>();
    const auto conversion = in.ast.get<ast::ImplicitConversion>(invocation.callee.id);
    check(invocation.function == entity && invocation.callee.at == 0 && node.width() == 6 + 2 * levels &&
          conversion.conversion == ast::ConversionKind::function_to_pointer &&
          conversion.info.type == callee.info.type && conversion.operand.at == 0, text);
    auto id = conversion.operand.id;
    auto at = node.offset();
    for (unsigned i = 0; i < levels; ++i) {
      check(in.ast.is<ast::Paren>(id) && in.ast.width(id) == 1 + 2 * (levels - i), text);
      if (!in.ast.is<ast::Paren>(id)) break;
      const auto paren = in.ast.get<ast::Paren>(id);
      check(paren.info.type == fn_type && paren.info.category == designator.info.category &&
            paren.operand.at == 1 && input.region.site(at).offset == text.find('(') + i, text);
      id = paren.operand.id;
      at += paren.operand.at;
    }
    check(id == callee.operand.id && input.region.site(at).offset == text.find("callee"),
          "the same declaration reference is anchored at the grouped name");
    const auto args = in.ast.children(invocation.args);
    check(args.size() == 2 && args[0].at == 2 + 2 * levels && args[1].at == 4 + 2 * levels &&
          input.region.site(node.offset() + args[0].at).offset == text.find('4') &&
          input.region.site(node.offset() + args[1].at).offset == text.find('7'), text);
  }
  const auto depth = [](unsigned count) {
    return std::string(count, '(') + "callee" + std::string(count, ')') + "()";
  };
  const auto limit = pp::preprocess(session, "return " + depth(127) + ";", "depth.c");
  const auto deepest = analyze(limit.region, no_params);
  check(limit.diags.empty() && deepest && builder.width(*deepest) == 257, "127 groups and one call fit");
  reject(depth(128), no_params, unsupported_argument, 0);
  reject("(callee(4,7)", decl, unsupported_designator, 0);
  reject("((other))(4,7)", decl, unresolved_function, 2);
  reject("(callee)(4,)", decl, expected_argument, 6);
  reject("((callee))(4)", decl, wrong_argument_count, 7);
  reject("other(4,7)", decl, unresolved_function, 0);
  auto unresolved = decl;
  unresolved.entity = ast::EntityId::none;
  reject("callee(4,7)", unresolved, unresolved_function, 0);
  reject("callee", decl, expected_open_paren, 1);
  reject("callee(4,7", decl, expected_close_paren, 5);
  reject("callee(4,)", decl, expected_argument, 4);
  reject("callee(4)", decl, wrong_argument_count, 3);
  reject("callee(4,7,1)", decl, wrong_argument_count, 6);
  reject("callee(4,++x)", decl, unsupported_argument, 5);
  reject("callee(4,g())", decl, unresolved_function, 4);
  reject("callee(4,saved)", decl, unsupported_argument, 4);
  reject("callee(4,missing)", decl, unsupported_argument, 4, c23::ResolveIntLocal{resolve});
  reject("callee(saved,)", decl, expected_argument, 4, c23::ResolveIntLocal{resolve});
  reject("callee(saved+3,missing)", decl, unsupported_argument, 6, c23::ResolveIntLocal{resolve});
  reject("callee(4+3,)", decl, expected_argument, 6);
  {
    constexpr std::string_view nested = "return callee(4, _Generic(1, int: 2, signed int: 3));";
    const auto input = pp::preprocess(session, nested, "reject.c");
    const auto before = builder.draft_count();
    const auto rejected = analyze(input.region, decl);
    check(input.diags.empty() && !rejected && rejected.error().problem == unsupported_argument &&
          rejected.error().argument == c23::IntExpressionProblem::duplicate_generic_type &&
          rejected.error().token < input.region.size() &&
          input.region.site(rejected.error().token).offset == nested.find("signed"),
          "the standalone call retains the nested expression problem and its token");
    check(builder.draft_count() == before, "a rejected generic association leaves no argument drafts");
  }
  reject("callee(4,7.0)", decl, unsupported_argument, 4);
  reject("callee(4,08)", decl, invalid_integer_constant, 4);
  reject("callee(4,7)+1", decl, unexpected_token_after_call, 6);
  auto with_pointer = decl;
  with_pointer.type = ast::function_type(in, int_type, std::array{int_type, pointer}, {.linkage = ast::LangLinkage::c});
  const c23::ResolveIntLocal slot{resolve};
  reject(R"(callee("Q", L"x", "A", "B"))", text_function, unsupported_argument, 4);
  reject(R"(callee(4,"Q"))", with_pointer, incompatible_address_argument, 4);
  reject(R"(callee("Q",7))", decl, unsupported_argument, 2);
  reject("callee(4,&saved)", decl, incompatible_address_argument, 4, slot);
  reject("callee(4,saved)", with_pointer, pointer_argument_requires_address, 4, slot);
  reject("callee(4,(saved))", with_pointer, pointer_argument_requires_address, 4, slot);
  reject("callee(4,1U)", with_pointer, nonzero_pointer_argument, 4);
  reject("callee(4,(1ULL))", with_pointer, nonzero_pointer_argument, 5);
  reject("callee((nullptr),7)", decl, nullptr_requires_pointer, 3);
  // N3096 §6.4.4.1 permits the bit-precise uwb suffix. The C++ size suffix z is invalid in C.
  reject("callee(4,0uwb)", with_pointer, unsupported_argument, 4);
  reject("callee(4,0z)", with_pointer, invalid_integer_constant, 4);
  reject("callee(4,nullptr+1)", with_pointer, unsupported_argument, 5);
  for (const auto expression : {"callee(4,5-5)", "callee(4,false)"}) {
    const auto input = pp::preprocess(session, std::format("return {};", expression), "zero-call.c");
    check(input.diags.empty() && analyze(input.region, with_pointer), expression);
  }
  reject("callee(4,5-5,6)", with_pointer, wrong_argument_count, 8);
  reject("callee(4,5-4)", with_pointer, pointer_argument_requires_address, 4);
  for (const auto expression : {"callee(4,&(saved))", "callee(4,&saved+1)", "callee(4,&saved != 0)"}) {
    const auto input = pp::preprocess(session, std::format("return {};", expression), "address.c");
    const auto& function = std::string_view(expression).contains("!=") ? decl : with_pointer;
    check(input.diags.empty() && analyze(input.region, function, slot), expression);
  }
  reject("callee(4,&missing)", with_pointer, unsupported_address_operand, 5, slot);
  reject("callee(4,&saved)", with_pointer, unsupported_address_operand, 5);
  reject("callee(4,&(saved, saved))", with_pointer, unsupported_address_operand, 5, slot);

  auto wrong = decl;
  wrong.type = ast::function_type(in, int_type, int_params);
  reject("callee(4,7)", wrong, unsupported_prototype, 0);
  wrong.type = ast::function_type(in, int_type, int_params, {.variadic = true, .linkage = ast::LangLinkage::c});
  reject("callee(4,7)", wrong, unsupported_prototype, 0);
  const auto floating = ast::builtin(in, ast::Builtin::double_);
  wrong.type = ast::function_type(in, floating, int_params, {.linkage = ast::LangLinkage::c});
  reject("callee(4,7)", wrong, unsupported_prototype, 0);
  wrong.type = ast::function_type(in, ast::with_cv(int_type, ast::Cv::const_), int_params,
                                  {.linkage = ast::LangLinkage::c});
  reject("callee(4,7)", wrong, unsupported_prototype, 0);
  wrong.type = ast::function_type(in, int_type, std::array{int_type, floating}, {.linkage = ast::LangLinkage::c});
  reject("callee(4,7)", wrong, unsupported_prototype, 0);
  wrong = decl;
  wrong.kind = ast::DeclKind::variable;
  reject("callee(4,7)", wrong, unsupported_prototype, 0);
  return unit::result("c23.direct_int_call");
}
