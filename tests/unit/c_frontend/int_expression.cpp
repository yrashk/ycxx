// Feed shared preprocessing token fixtures directly to the C analyzer.
import std;
import ycxx.ast;
import ycxx.c23.int_expression;
import ycxx.lex;
import ycxx.pp;
import ycxx.unit;

using namespace ycxx;
using c23::IntExpressionProblem;
using unit::check;

int main() {
  ast::Interners in;
  const auto& target = ast::x86_64_linux;
  const auto int_type = ast::builtin(in, ast::Builtin::int_);
  constexpr ast::u32 begin = 1;  // skip the written `return`
  auto preprocessed = [](std::string_view source) {
    return pp::preprocess(std::format("return {};", source), "int-expression.c");
  };
  auto parse = [&](ast::Builder& builder, const pp::Region& region) {
    return c23::analyze_int_expression(in, builder, target, region, begin,
                                       ast::u32(region.tokens.size() - 2));  // exclude the semicolon and EOF
  };
  auto normalize = [&](std::string_view source) {
    const auto pp = preprocessed(source);
    ast::Builder builder(in);
    const auto node = parse(builder, pp.region);
    check(pp.diags.empty() && node.has_value(), source);
    return node ? builder.commit(node->node) : ast::NodeId::none;
  };
  auto binary = [&](ast::NodeId node, ast::BinaryOp op, ast::u32 width,
                    ast::Builtin type = ast::Builtin::int_) -> std::optional<ast::Binary> {
    if (node == ast::NodeId::none || !in.ast.is<ast::Binary>(node)) {
      check(false, "expected a shared binary node");
      return std::nullopt;
    }
    const auto result = in.ast.get<ast::Binary>(node);
    check(result.op == op && in.ast.width(node) == width && result.info.type == ast::builtin(in, type) &&
          result.info.category == ast::ValueCategory::prvalue, "binary operation, result type and token width");
    return result;
  };
  auto literal = [&](ast::NodeId node, ast::u64 v, ast::Builtin builtin = ast::Builtin::int_) {
    bool matches = node != ast::NodeId::none && in.ast.is<ast::Literal>(node);
    if (matches) {
      const auto expr = in.ast.get<ast::Literal>(node);
      const auto type = ast::builtin(in, builtin);
      const auto expected = ast::int_value(in, target, type, ast::Bits128{v, 0});
      matches = expr.info.type == type && expr.info.category == ast::ValueCategory::prvalue && expr.value == expected;
    }
    check(matches, "typed literal value");
  };

  // N3096 §§6.5.5 and 6.5.6. Multiplication binds more tightly and subtraction groups to the left.
  const auto precedence = normalize("2+3*4");
  if (const auto add = binary(precedence, ast::BinaryOp::add, 5)) {
    check(add->lhs.at == 0 && add->rhs.at == 2, "add children are placed at their own first tokens");
    literal(add->lhs.id, 2);
    if (const auto mul = binary(add->rhs.id, ast::BinaryOp::mul, 3)) {
      check(mul->lhs.at == 0 && mul->rhs.at == 2, "multiply children have parent-relative positions");
      literal(mul->lhs.id, 3);
      literal(mul->rhs.id, 4);
    }
  }
  if (const auto sub = binary(normalize("9-3-2"), ast::BinaryOp::sub, 5)) {
    check(sub->rhs.at == 4, "left-associative root's right operand is the last literal");
    literal(sub->rhs.id, 2);
    if (const auto first = binary(sub->lhs.id, ast::BinaryOp::sub, 3)) {
      literal(first->lhs.id, 9);
      literal(first->rhs.id, 3);
    }
  }

  const auto grouped = normalize("(2+3)*4");
  if (const auto mul = binary(grouped, ast::BinaryOp::mul, 7)) {
    check(mul->rhs.at == 6, "right operand follows the closing parenthesis and multiply token");
    if (in.ast.is<ast::Paren>(mul->lhs.id)) {
      const auto paren = in.ast.get<ast::Paren>(mul->lhs.id);
      check(paren.operand.at == 1 && in.ast.width(mul->lhs.id) == 5 && paren.info.type == int_type,
            "parentheses retain their own span and int value type");
      binary(paren.operand.id, ast::BinaryOp::add, 3);
    } else {
      check(false, "written parentheses are represented in the tree");
    }
  }
  check(normalize("0b10 + (03 * 0x4)") != precedence, "written grouping retains a distinct tree");
  check(normalize("0b10 + 03 * 0x4") == precedence, "constant spellings normalize to the same typed expression");

  const auto choice = normalize("1 ? -1 : 2u");
  if (in.ast.is<ast::Conditional>(choice)) {
    const auto conditional = in.ast.get<ast::Conditional>(choice);
    const auto unsigned_type = ast::builtin(in, ast::Builtin::unsigned_int);
    check(conditional.info.type == unsigned_type && conditional.info.category == ast::ValueCategory::prvalue &&
          in.ast.width(choice) == 6, "the conditional has the common unsigned prvalue type and retains its span");
    check(conditional.condition.at == 0 && conditional.then_.at == 2 && conditional.else_.at == 5,
          "conditional children begin at the written first token of each operand");
    const auto condition = in.ast.get<ast::ImplicitConversion>(conditional.condition.id);
    check(condition.conversion == ast::ConversionKind::boolean &&
          condition.info.type == ast::builtin(in, ast::Builtin::bool_), "convert the full first operand to bool");
    const auto converted = in.ast.get<ast::ImplicitConversion>(conditional.then_.id);
    check(converted.conversion == ast::ConversionKind::integral && converted.info.type == unsigned_type &&
          in.ast.is<ast::Unary>(converted.operand.id), "the signed arm is converted inside its branch");
    literal(conditional.else_.id, 2, ast::Builtin::unsigned_int);
  } else {
    check(false, "reuse the shared conditional node");
  }

  const auto nested = normalize("0 || 1 ? 0 ? 8 : 5 : 0 ? 9 : 4");
  if (in.ast.is<ast::Conditional>(nested)) {
    const auto conditional = in.ast.get<ast::Conditional>(nested);
    check(conditional.then_.at == 4 && conditional.else_.at == 10 && in.ast.width(nested) == 15 &&
          in.ast.is<ast::Conditional>(conditional.then_.id) && in.ast.is<ast::Conditional>(conditional.else_.id) &&
          in.ast.width(conditional.then_.id) == 5 && in.ast.width(conditional.else_.id) == 5,
          "logical OR binds first and both inner conditionals retain independent operand spans");
    check(in.ast.width(conditional.condition.id) == 3, "the whole logical OR feeds the condition");
  } else {
    check(false, "nested choices form a shared conditional");
  }

  // N3096 §§6.5.15, 6.5.17. The middle arm is an expression.
  // A comma after the last arm instead sequences the entire conditional.
  {
    const auto id = normalize("1 ? 2, 3 : 4, 5U, (short)6");
    const auto outer = in.ast.get<ast::OrderedBinary>(id);
    const auto discard = in.ast.get<ast::ImplicitConversion>(outer.lhs.id);
    const auto inner = in.ast.get<ast::OrderedBinary>(discard.operand.id);
    const auto first = in.ast.get<ast::ImplicitConversion>(inner.lhs.id);
    const auto select = in.ast.get<ast::Conditional>(first.operand.id);
    const auto middle = in.ast.get<ast::OrderedBinary>(select.then_.id);
    check(outer.op == ast::OrderedOp::comma && outer.info.type == ast::builtin(in, ast::Builtin::short_) &&
          outer.info.category == ast::ValueCategory::prvalue && outer.lhs.at == 0 && outer.rhs.at == 10 &&
          in.ast.width(id) == 14 && in.ast.width(outer.rhs.id) == 4,
          "the result has the right operand's type without integer promotion");
    check(discard.conversion == ast::ConversionKind::to_void && first.conversion == ast::ConversionKind::to_void &&
          discard.info.type == ast::builtin(in, ast::Builtin::void_) && first.info.type == discard.info.type &&
          inner.op == ast::OrderedOp::comma && inner.info.type == ast::builtin(in, ast::Builtin::unsigned_int) &&
          inner.lhs.at == 0 && inner.rhs.at == 8 && in.ast.width(outer.lhs.id) == 9,
          "left association discards each preceding result");
    check(select.then_.at == 2 && select.else_.at == 6 && in.ast.width(first.operand.id) == 7 &&
          middle.op == ast::OrderedOp::comma && middle.info.type == int_type &&
          middle.lhs.at == 0 && middle.rhs.at == 2 && in.ast.width(select.then_.id) == 3,
          "the selected middle arm contains both operands before the colon");
    literal(middle.rhs.id, 3);
    literal(select.else_.id, 4);
    literal(inner.rhs.id, 5, ast::Builtin::unsigned_int);
  }
  if (const auto sum = binary(normalize("(1, 2) + 3"), ast::BinaryOp::add, 7)) {
    const auto grouped = in.ast.get<ast::Paren>(sum->lhs.id);
    check(sum->rhs.at == 6 && grouped.operand.at == 1 &&
          in.ast.get<ast::OrderedBinary>(grouped.operand.id).op == ast::OrderedOp::comma,
          "grouping completes a comma expression before addition");
  }

  // N3096 §6.5.3.4, N3220 §6.5.4.4. A complete non-VLA operand
  // normalizes to a target size_t literal covering the written operator.
  const auto long_size = normalize("sizeof(volatile long int const)");
  literal(long_size, 8, target.size_type);
  check(long_size != ast::NodeId::none && in.ast.width(long_size) == 7,
        "qualified sizeof retains the entire written token range");
  literal(normalize("sizeof(bool)"), 1, target.size_type);
  literal(normalize("sizeof(signed char)"), 1, target.size_type);
  if (const auto product = binary(normalize("sizeof(short) * 3U"), ast::BinaryOp::mul, 6, target.size_type)) {
    literal(product->lhs.id, 2, target.size_type);
    check(product->rhs.at == 5, "a following operand starts after the full sizeof range");
  }
  if (const auto sum = binary(normalize("sizeof -3 + 7U"), ast::BinaryOp::add, 5, target.size_type)) {
    literal(sum->lhs.id, 4, target.size_type);
    check(in.ast.width(sum->lhs.id) == 3 && sum->rhs.at == 4,
          "the unary operand stops before the following binary operator");
  }
  if (const auto sum = binary(normalize("sizeof(const unsigned short *) + 1"), ast::BinaryOp::add, 9,
                              target.size_type)) {
    literal(sum->lhs.id, 8, target.size_type);
    check(sum->rhs.at == 8 && in.ast.width(sum->lhs.id) == 7,
          "an integer pointer uses pointer layout and stops before the following operator");
  }
  const auto before_division = in.ast.size(ast::Nodes::index_of<ast::Binary>());
  const auto unevaluated_size = normalize("sizeof(9L / 0)");
  literal(unevaluated_size, 8, target.size_type);
  check(unevaluated_size != ast::NodeId::none && in.ast.width(unevaluated_size) == 6 &&
        in.ast.size(ast::Nodes::index_of<ast::Binary>()) == before_division,
        "a complete non-VLA size retains the operand span without committing its division");
  literal(normalize("sizeof('Y' == 0)"), 4, target.size_type);
  literal(normalize("sizeof(sizeof(+4))"), 8, target.size_type);

  // Exercise C keyword promotion and the LP64/ILP32 layout boundary.
  pp::DiskHost host;
  // #3630. N3096 §§6.4.1, 6.5.3.4. Make a scalar's alignment
  // distinguishable from its size, even on targets where they coincide.
  const auto distinct = [&] {
    auto abi = target;
    abi.layout[std::to_underlying(ast::Builtin::long_double)].align = 8;
    return abi;
  }();
  for (const auto* abi : {&ast::x86_64_linux, &ast::aarch64_linux, &ast::aarch64_darwin,
                          &ast::wasm32_wasip1, &distinct}) {
    pp::Config config;
    config.target = abi;
    config.standard = lex::SourceStandard::c23;
    pp::Session session(host, config);
    const auto word = abi == &ast::wasm32_wasip1 ? 4u : 8u;
    const auto extended = abi == &ast::aarch64_darwin || abi == &distinct ? 8u : 16u;
    struct SizeCase {
      std::string_view expression;
      ast::u32 bytes;
      ast::u32 width;
    };
    for (const auto& [expression, bytes, width] : std::array{
             SizeCase{"alignof(volatile long double const)", extended, 7},
             SizeCase{"_Alignof(const _Bool)", 1, 5}, SizeCase{"alignof(float)", 4, 4},
             SizeCase{"_Alignof(volatile double)", 8, 5}, SizeCase{"alignof(unsigned short int)", 2, 6},
             SizeCase{"alignof(long)", word, 4}, SizeCase{"_Alignof(void *)", word, 5},
             SizeCase{"alignof(int[3])", 4, 7}, SizeCase{"_Alignof(short[2][5])", 2, 10},
             SizeCase{"sizeof true", 1, 2}, SizeCase{"sizeof false", 1, 2},
             SizeCase{"sizeof(char)", 1, 4}, SizeCase{"sizeof(unsigned short)", 2, 5},
             SizeCase{"sizeof(const _Bool)", 1, 5}, SizeCase{"sizeof(long)", word, 4},
             SizeCase{"sizeof(int[3])", 12, 7}, SizeCase{"sizeof(void *[2 + 1])", 3 * word, 10},
             SizeCase{"sizeof(int **)", word, 6}, SizeCase{"sizeof(const int *const **)", word, 9},
             SizeCase{"sizeof(void *)", word, 5}, SizeCase{"sizeof(long long)", 8, 5},
             SizeCase{R"(sizeof "")", 1, 2}, SizeCase{R"(sizeof (("A\0" "B")))", 4, 7},
             SizeCase{R"(sizeof (0, "xy"))", word, 6},
             SizeCase{R"(sizeof ("abc" + 1))", word, 6}, SizeCase{R"(sizeof "abc"[1])", 1, 5}}) {
      const auto input = pp::preprocess(session, std::format("return {};", expression), "sizeof.c");
      ast::Builder builder(in);
      const auto result = c23::analyze_int_expression(in, builder, *abi, input.region, begin,
                                                      ast::u32(input.region.tokens.size() - 2));
      check(input.diags.empty() && result, expression);
      if (!result) continue;
      if (expression.starts_with("alignof") || expression.starts_with("_Alignof"))
        check(input.region.tokens[begin].kind == lex::Tk::kw_alignof, expression);
      if (expression.contains("_Bool"))
        check(input.region.tokens[begin + 3].kind == lex::Tk::kw_bool, "promote the C _Bool spelling");
      const auto type = ast::builtin(in, abi->size_type);
      const auto node = builder.commit(result->node);
      check(result->type == type && result->category == ast::ValueCategory::prvalue &&
            in.ast.is<ast::Literal>(node) && in.ast.get<ast::Literal>(node).info.type == type &&
            in.ast.get<ast::Literal>(node).value == ast::int_value(in, *abi, type, bytes) &&
            in.ast.width(node) == width, expression);
    }
  }

  const auto character = normalize("'A'");
  literal(character, 65);
  check(character == normalize("65") && in.ast.width(character) == 1,
        "ordinary character constant is the same canonical int value, with a single token width");
  literal(normalize(R"('\n')"), 10);
  literal(normalize(R"('\x41')"), 65);
  literal(normalize(R"('\101')"), 65);
  // N3096 §6.4.4.4/11. The ordinary character constant has type int
  // after interpreting the numeric escape in the target's plain char.
  for (const auto* machine : {&ast::x86_64_linux, &ast::aarch64_linux}) {
    for (const auto& [text, byte] : std::array{std::pair{R"('\xFF')", 255}, std::pair{R"('\377')", 255},
                                              std::pair{R"('\x80')", 128}, std::pair{R"('\177')", 127}}) {
      const auto input = preprocessed(text);
      ast::Builder builder(in);
      const auto result = c23::analyze_int_expression(in, builder, *machine, input.region, begin, begin + 1);
      check(input.diags.empty() && result && result->type == int_type, text);
      if (!result) continue;
      const auto node = in.ast.get<ast::Literal>(builder.commit(result->node));
      const auto expected = machine->char_signed && byte >= 128 ? byte - 256 : byte;
      check(node.info.type == int_type && node.value == ast::int_value(in, *machine, int_type, expected), text);
    }
  }
  literal(normalize(R"('\0')"), 0);
  const auto from_macro = pp::preprocess("#define LETTER 'A'\nreturn LETTER;", "character-macro.c");
  ast::Builder macro_builder(in);
  const auto expanded = parse(macro_builder, from_macro.region);
  check(expanded && macro_builder.commit(expanded->node) == character && from_macro.region.locs[begin].expansion != 0,
        "a macro-expanded character keeps attribution and the same typed value");
  if (const auto add = binary(normalize("'A'+2"), ast::BinaryOp::add, 3)) {
    check(add->lhs.at == 0 && add->rhs.at == 2, "character and integer operands keep their token locations");
    literal(add->lhs.id, 65);
    literal(add->rhs.id, 2);
  }

  using enum ast::Builtin;
  // N3096 §§6.3.1.2–3, 6.5.4 and N3220 §6.5.5. Even an identity
  // cast has a written type name and yields a non-lvalue.
  struct CastCase {
    std::string_view type;
    ast::Builtin destination;
    ast::u32 words;
  };
  for (const auto& [type, destination, words] : std::array{
           CastCase{"bool", bool_, 1}, CastCase{"char", char_, 1}, CastCase{"signed char", signed_char, 2},
           CastCase{"unsigned char", unsigned_char, 2}, CastCase{"short", short_, 1},
           CastCase{"unsigned short int", unsigned_short, 3}, CastCase{"int", int_, 1},
           CastCase{"unsigned", unsigned_int, 1}, CastCase{"long", long_, 1},
           CastCase{"long unsigned int", unsigned_long, 3}, CastCase{"signed long long", long_long, 3},
           CastCase{"unsigned long long int", unsigned_long_long, 4}}) {
    const auto text = std::format("({}) 258", type);
    const auto id = normalize(text);
    check(id != ast::NodeId::none && in.ast.is<ast::ImplicitConversion>(id), text);
    if (id == ast::NodeId::none || !in.ast.is<ast::ImplicitConversion>(id)) continue;
    const auto cast = in.ast.get<ast::ImplicitConversion>(id);
    const auto kind = destination == bool_ ? ast::ConversionKind::boolean : ast::ConversionKind::integral;
    check(cast.info.type == ast::builtin(in, destination) && cast.info.category == ast::ValueCategory::prvalue &&
          cast.conversion == kind && cast.operand.at == words + 2 && in.ast.width(id) == words + 3, text);
    literal(cast.operand.id, 258);
  }
  // The outer cast binds more tightly than multiplication. The inner
  // conversion follows the complete parenthesized addition.
  if (const auto mul = binary(normalize("(int)(unsigned char)(255UL + 2UL) * 3"), ast::BinaryOp::mul, 14)) {
    const auto outer = in.ast.get<ast::ImplicitConversion>(mul->lhs.id);
    const auto inner = in.ast.get<ast::ImplicitConversion>(outer.operand.id);
    const auto group = in.ast.get<ast::Paren>(inner.operand.id);
    check(mul->rhs.at == 13 && outer.operand.at == 3 && outer.info.type == int_type &&
          inner.operand.at == 4 && inner.info.type == ast::builtin(in, unsigned_char) &&
          in.ast.width(inner.operand.id) == 5, "nested casts retain independent offsets");
    binary(group.operand.id, ast::BinaryOp::add, 3, unsigned_long);
  }
  literal(normalize("2147483648"), 2147483648u, long_);
  literal(normalize("0x80000000"), 2147483648u, unsigned_int);
  literal(normalize("020000000000"), 2147483648u, unsigned_int);
  literal(normalize("0b10000000000000000000000000000000"), 2147483648u, unsigned_int);
  literal(normalize("0x8000000000000000L"), ast::u64{1} << 63, unsigned_long);
  literal(normalize("18446744073709551615ULL"), ~ast::u64{0}, unsigned_long_long);
  auto conversion = [&](ast::NodeId node, ast::Builtin from, ast::Builtin to, ast::u64 value) {
    const bool is_conversion = in.ast.is<ast::ImplicitConversion>(node);
    check(is_conversion, "usual arithmetic conversion has an explicit node");
    if (!is_conversion) return;
    const auto expr = in.ast.get<ast::ImplicitConversion>(node);
    check(expr.info.type == ast::builtin(in, to) && expr.conversion == ast::ConversionKind::integral &&
          expr.operand.at == 0 && in.ast.width(node) == 1, "integral conversion preserves operand type and span");
    literal(expr.operand.id, value, from);
  };
  if (const auto add = binary(normalize("1L + 2U"), ast::BinaryOp::add, 3, long_)) {
    literal(add->lhs.id, 1, long_);
    conversion(add->rhs.id, unsigned_int, long_, 2);
  }
  if (const auto mul = binary(normalize("1LL * 2UL"), ast::BinaryOp::mul, 3, unsigned_long_long)) {
    conversion(mul->lhs.id, long_long, unsigned_long_long, 1);
    conversion(mul->rhs.id, unsigned_long, unsigned_long_long, 2);
  }
  if (const auto sub = binary(normalize("1ULL - 2L"), ast::BinaryOp::sub, 3, unsigned_long_long)) {
    literal(sub->lhs.id, 1, unsigned_long_long);
    conversion(sub->rhs.id, long_, unsigned_long_long, 2);
  }
  if (const auto add = binary(normalize("'A' + 2U"), ast::BinaryOp::add, 3, unsigned_int)) {
    conversion(add->lhs.id, int_, unsigned_int, 65);
    literal(add->rhs.id, 2, unsigned_int);
  }

  // N3096 §6.5.7, N3220 §6.5.8. Promote each operand independently,
  // preserve the left type, and leave operand evaluation unsequenced.
  if (const auto shift = binary(normalize("'A' << 3ULL"), ast::BinaryOp::shl, 3)) {
    check(shift->lhs.at == 0 && shift->rhs.at == 2, "shift operands retain their written positions");
    literal(shift->lhs.id, 65);
    literal(shift->rhs.id, 3, unsigned_long_long);
  }
  if (const auto shift = binary(normalize("1U << 3LL"), ast::BinaryOp::shl, 3, unsigned_int)) {
    literal(shift->lhs.id, 1, unsigned_int);
    literal(shift->rhs.id, 3, long_long);
  }
  if (const auto shift = binary(normalize("1L >> 1U"), ast::BinaryOp::shr, 3, long_)) {
    literal(shift->lhs.id, 1, long_);
    literal(shift->rhs.id, 1, unsigned_int);
  }
  if (const auto bitwise = binary(normalize("1 & 2 << 3"), ast::BinaryOp::bit_and, 5)) {
    check(bitwise->rhs.at == 2, "a shift binds more tightly than bitwise AND");
    binary(bitwise->rhs.id, ast::BinaryOp::shl, 3);
  }
  if (const auto shift = binary(normalize("15 >> 2 >> 1"), ast::BinaryOp::shr, 5)) {
    binary(shift->lhs.id, ast::BinaryOp::shr, 3);
    literal(shift->rhs.id, 1);
  }

  // N3096 §6.5.5. Multiplicative operators group left and use the common arithmetic type.
  if (const auto product = binary(normalize("19U / 3 % 2 * 4"), ast::BinaryOp::mul, 7, unsigned_int)) {
    check(product->rhs.at == 6, "the product follows both division and remainder");
    conversion(product->rhs.id, int_, unsigned_int, 4);
    if (const auto rem = binary(product->lhs.id, ast::BinaryOp::rem, 5, unsigned_int)) {
      check(rem->rhs.at == 4, "the remainder follows division");
      conversion(rem->rhs.id, int_, unsigned_int, 2);
      if (const auto div = binary(rem->lhs.id, ast::BinaryOp::div, 3, unsigned_int))
        conversion(div->rhs.id, int_, unsigned_int, 3);
    }
  }

  auto predicate = [&](ast::NodeId node, ast::u32 width) {
    if (node == ast::NodeId::none || !in.ast.is<ast::ImplicitConversion>(node)) {
      check(false, "the shared predicate must be normalized to the C int result type");
      return ast::NodeId::none;
    }
    const auto normalized = in.ast.get<ast::ImplicitConversion>(node);
    check(normalized.conversion == ast::ConversionKind::integral && normalized.info.type == int_type &&
          normalized.info.category == ast::ValueCategory::prvalue && normalized.operand.at == 0 &&
          in.ast.width(node) == width && in.ast.width(normalized.operand.id) == width,
          "the C predicate has an explicit int result and keeps its token range");
    return normalized.operand.id;
  };
  auto comparison = [&](ast::NodeId node, ast::BinaryOp op, ast::u32 width) {
    return binary(predicate(node, width), op, width, bool_);
  };
  if (const auto lt = comparison(normalize("1LL < 2UL"), ast::BinaryOp::lt, 3)) {
    conversion(lt->lhs.id, long_long, unsigned_long_long, 1);
    conversion(lt->rhs.id, unsigned_long, unsigned_long_long, 2);
  }
  if (const auto eq = comparison(normalize("1+2*3<8==9>=9"), ast::BinaryOp::eq, 11)) {
    check(eq->rhs.at == 8, "the right relational operand begins after equality");
    if (const auto lt = comparison(eq->lhs.id, ast::BinaryOp::lt, 7)) {
      check(lt->rhs.at == 6, "arithmetic binds more tightly than the relational predicate");
      binary(lt->lhs.id, ast::BinaryOp::add, 5);
    }
    comparison(eq->rhs.id, ast::BinaryOp::ge, 3);
  }
  if (const auto lt = comparison(normalize("3<2<1"), ast::BinaryOp::lt, 5)) {
    comparison(lt->lhs.id, ast::BinaryOp::lt, 3);
    literal(lt->rhs.id, 1);
  }
  if (const auto ne = comparison(normalize("2!=3!=1"), ast::BinaryOp::ne, 5)) {
    comparison(ne->lhs.id, ast::BinaryOp::ne, 3);
    literal(ne->rhs.id, 1);
  }
  comparison(normalize("2 <= 3"), ast::BinaryOp::le, 3);
  comparison(normalize("2 > 3"), ast::BinaryOp::gt, 3);

  // N3096 §§6.5.10–12. Equality binds more tightly than AND, then XOR, then OR.
  if (const auto either = binary(normalize("1 | 2 ^ 3 & 4 == 5"), ast::BinaryOp::bit_or, 9)) {
    if (const auto exclusive = binary(either->rhs.id, ast::BinaryOp::bit_xor, 7)) {
      if (const auto both = binary(exclusive->rhs.id, ast::BinaryOp::bit_and, 5)) {
        check(either->rhs.at == 2 && exclusive->rhs.at == 2 && both->rhs.at == 2,
              "nested bitwise right operands have parent-relative offsets");
        comparison(both->rhs.id, ast::BinaryOp::eq, 3);
      }
    }
  }
  if (const auto mask = binary(normalize("1U & 4294967296ULL"), ast::BinaryOp::bit_and, 3, unsigned_long_long)) {
    conversion(mask->lhs.id, unsigned_int, unsigned_long_long, 1);
    literal(mask->rhs.id, 4294967296ULL, unsigned_long_long);
  }

  auto truth = [&](ast::NodeId node) {
    if (node == ast::NodeId::none || !in.ast.is<ast::ImplicitConversion>(node)) {
      check(false, "logical operands undergo boolean conversion");
      return ast::NodeId::none;
    }
    const auto test = in.ast.get<ast::ImplicitConversion>(node);
    check(test.conversion == ast::ConversionKind::boolean && test.info.type == ast::builtin(in, bool_) &&
          test.operand.at == 0 && in.ast.width(node) == in.ast.width(test.operand.id),
          "testing for nonzero retains the full operand source range");
    return test.operand.id;
  };

  // N3096 §6.5.3.3. Unary arithmetic uses the promoted type, logical negation yields int.
  auto unary = [&](ast::NodeId node, ast::UnaryOp op, ast::Builtin type, ast::u32 width) {
    if (node == ast::NodeId::none || !in.ast.is<ast::Unary>(node)) {
      check(false, "expected a shared unary node");
      return ast::NodeId::none;
    }
    const auto result = in.ast.get<ast::Unary>(node);
    check(result.op == op && result.info.type == ast::builtin(in, type) && result.operand.at == 1 &&
          result.info.category == ast::ValueCategory::prvalue && in.ast.width(node) == width,
          "unary operator, promoted type and relative operand position");
    return result.operand.id;
  };
  if (const auto sub = binary(normalize("2- -3"), ast::BinaryOp::sub, 4))
    literal(unary(sub->rhs.id, ast::UnaryOp::minus, int_, 2), 3);
  const auto plus = unary(normalize("~+3ULL"), ast::UnaryOp::compl_, unsigned_long_long, 3);
  literal(unary(plus, ast::UnaryOp::plus, unsigned_long_long, 2), 3, unsigned_long_long);
  const auto negated = predicate(normalize("!4294967296ULL"), 2);
  literal(truth(unary(negated, ast::UnaryOp::not_, bool_, 2)), 4294967296ULL, unsigned_long_long);

  // N3096 §§6.5.13–14. Conditional evaluation needs the ordered node for each logical operator.
  auto logical = [&](ast::NodeId node, ast::OrderedOp op, ast::u32 width) -> std::optional<ast::OrderedBinary> {
    const auto id = predicate(node, width);
    if (id == ast::NodeId::none || !in.ast.is<ast::OrderedBinary>(id)) {
      check(false, "logical operators must short circuit");
      return std::nullopt;
    }
    const auto result = in.ast.get<ast::OrderedBinary>(id);
    check(result.op == op && result.info.type == ast::builtin(in, bool_) && result.lhs.at == 0,
          "the internal short-circuit predicate has a boolean result");
    return result;
  };
  if (const auto any = logical(normalize("1 || 2 | 4 && 4294967296ULL"), ast::OrderedOp::logical_or, 7)) {
    check(any->rhs.at == 2, "logical OR locates the complete right operand");
    literal(truth(any->lhs.id), 1);
    if (const auto both = logical(truth(any->rhs.id), ast::OrderedOp::logical_and, 5)) {
      check(both->rhs.at == 4, "the bitwise expression binds more tightly than logical AND");
      binary(truth(both->lhs.id), ast::BinaryOp::bit_or, 3);
      literal(truth(both->rhs.id), 4294967296ULL, unsigned_long_long);
    }
  }
  if (const auto both = logical(normalize("1 && 2 && 3"), ast::OrderedOp::logical_and, 5))
    logical(truth(both->lhs.id), ast::OrderedOp::logical_and, 3);

  // #4588. The standalone expression reader can have a local resolver
  // without a call context or file-scope enumerator lookup.
  {
    const auto local = in.names.intern("x");
    const auto resolve = [&](ast::NameId name) -> std::expected<ast::u32, IntExpressionProblem> {
      if (name == local) return 0;
      return std::unexpected(IntExpressionProblem::unresolved_identifier);
    };
    const auto tokens = preprocessed("x = missing");
    ast::Builder builder(in);
    const auto result = c23::analyze_int_expression(in, builder, target, tokens.region, begin, begin + 3,
                                                    c23::ResolveIntLocal{resolve});
    check(tokens.diags.empty() && !result && result.error().token == begin + 2 &&
          result.error().problem == IntExpressionProblem::unresolved_identifier,
          "a missing assignment operand is diagnosed without a call context");
  }

  // N3096 §6.3.2.1. A local must be read before its truth value is tested.
  {
    const auto pp = preprocessed("0 || x");
    auto resolve = [](ast::NameId) -> std::expected<ast::u32, IntExpressionProblem> { return 7; };
    ast::Builder builder(in);
    const auto result = c23::analyze_int_expression(in, builder, target, pp.region, begin, begin + 3,
                                                    c23::ResolveIntLocal{resolve});
    check(result && result->type == int_type && result->category == ast::ValueCategory::prvalue,
          "the C expression reader returns an int value for a logical expression with a local");
    if (result) {
      if (const auto any = logical(builder.commit(result->node), ast::OrderedOp::logical_or, 3)) {
        const auto read = truth(any->rhs.id);
        if (read != ast::NodeId::none && in.ast.is<ast::ImplicitConversion>(read)) {
          const auto value = in.ast.get<ast::ImplicitConversion>(read);
          check(value.conversion == ast::ConversionKind::lvalue_to_rvalue && value.operand.at == 0 &&
                in.ast.is<ast::LocalRef>(value.operand.id) && in.ast.get<ast::LocalRef>(value.operand.id).local == 7,
                "the converted operand reads the selected local slot");
        } else {
          check(false, "logical OR tests the local value");
        }
      }
    }
  }

  {
    constexpr std::string_view text = "(int) x";
    const auto input = preprocessed(text);
    const auto resolve = [](ast::NameId) -> std::expected<ast::u32, IntExpressionProblem> { return 4; };
    ast::Builder builder(in);
    const auto result = c23::analyze_int_expression(in, builder, target, input.region, begin, begin + 4,
                                                    c23::ResolveIntLocal{resolve});
    check(result && result->category == ast::ValueCategory::prvalue, "a cast reads the local even at the same type");
    if (result) {
      const auto cast = in.ast.get<ast::ImplicitConversion>(builder.commit(result->node));
      const auto read = in.ast.get<ast::ImplicitConversion>(cast.operand.id);
      check(cast.operand.at == 3 && cast.conversion == ast::ConversionKind::integral &&
            read.conversion == ast::ConversionKind::lvalue_to_rvalue && read.operand.at == 0 &&
            in.ast.width(cast.operand.id) == 1 && in.ast.get<ast::LocalRef>(read.operand.id).local == 4 &&
            input.region.site(begin + cast.operand.at).offset == std::string_view("return (int) x;").find('x'),
            "the read retains the source position of the local after the cast");
    }
  }

  auto expect_failure = [&](std::string_view source, IntExpressionProblem problem, ast::u32 offset) {
    const auto pp = preprocessed(source);
    ast::Builder builder(in);
    const auto result = parse(builder, pp.region);
    check(!result && result.error().problem == problem && result.error().token == begin + offset, source);
  };
  {
    std::string chain;
    for (unsigned i = 0; i < 128; ++i) chain += "sizeof ";
    literal(normalize(chain + "1"), 8, target.size_type);
    expect_failure(chain + "sizeof 1", IntExpressionProblem::nested_too_deeply, 0);
  }
  expect_failure("sizeof(void)", IntExpressionProblem::incomplete_sizeof_type, 2);
  expect_failure("sizeof(unsigned float)", IntExpressionProblem::invalid_sizeof_type, 3);
  expect_failure("sizeof(const)", IntExpressionProblem::invalid_sizeof_type, 3);
  expect_failure("sizeof(int", IntExpressionProblem::expected_close_paren, 3);
  expect_failure("sizeof(float)", IntExpressionProblem::unsupported_sizeof_operand, 2);
  expect_failure("sizeof(1 + )", IntExpressionProblem::expected_expression, 4);
  expect_failure("sizeof value", IntExpressionProblem::unresolved_identifier, 1);
  expect_failure("sizeof(2 + value)", IntExpressionProblem::unresolved_identifier, 4);
  expect_failure("sizeof(void *", IntExpressionProblem::expected_close_paren, 4);
  expect_failure("sizeof(int *name)", IntExpressionProblem::unsupported_sizeof_operand, 4);
  expect_failure("sizeof(float *)", IntExpressionProblem::unsupported_sizeof_operand, 2);
  expect_failure("(int)", IntExpressionProblem::expected_expression, 3);
  expect_failure("(unsigned short 7", IntExpressionProblem::expected_close_paren, 3);
  expect_failure("(int *) 7", IntExpressionProblem::nonzero_null_pointer_cast, 4);
  expect_failure("(unsigned signed) 7", IntExpressionProblem::unsupported_body_int_cast_type, 2);
  expect_failure("(double) 7", IntExpressionProblem::unsupported_body_int_cast_type, 1);
  expect_failure("2+", IntExpressionProblem::expected_expression, 2);
  expect_failure("(2+3", IntExpressionProblem::expected_close_paren, 4);
  expect_failure("(2/)", IntExpressionProblem::expected_expression, 3);
  expect_failure("2 % 3.0", IntExpressionProblem::unsupported_literal_type, 2);
  expect_failure("1 ? 2", IntExpressionProblem::expected_conditional_colon, 3);
  expect_failure("1 ? : 3", IntExpressionProblem::expected_expression, 2);
  expect_failure("1 ? 2 :", IntExpressionProblem::expected_expression, 4);
  expect_failure("1 ? 2, : 4", IntExpressionProblem::expected_expression, 4);
  expect_failure("1,", IntExpressionProblem::expected_expression, 2);
  expect_failure("1,,2", IntExpressionProblem::expected_expression, 2);
  expect_failure("1, missing", IntExpressionProblem::unresolved_identifier, 2);
  expect_failure("1, 2 = 3", IntExpressionProblem::invalid_assignment_target, 3);
  expect_failure("(1 + 2) = 3", IntExpressionProblem::invalid_assignment_target, 5);
  expect_failure("1 ? 2 : missing", IntExpressionProblem::unresolved_identifier, 4);
  expect_failure("2 <<", IntExpressionProblem::expected_expression, 2);
  expect_failure("1 < 2 &&", IntExpressionProblem::expected_expression, 4);
  expect_failure("1 || absent", IntExpressionProblem::unresolved_identifier, 2);
  expect_failure("1 & 2 << 3.0", IntExpressionProblem::unsupported_literal_type, 4);
  expect_failure("2 |", IntExpressionProblem::expected_expression, 2);
  expect_failure("2 ^ 1.0", IntExpressionProblem::unsupported_literal_type, 2);
  expect_failure("1 < 2.0", IntExpressionProblem::unsupported_literal_type, 2);
  expect_failure("1 <", IntExpressionProblem::expected_expression, 2);
  expect_failure("&2", IntExpressionProblem::unsupported_address_operand, 1);
  expect_failure("2- -", IntExpressionProblem::expected_expression, 3);
  expect_failure("!++x", IntExpressionProblem::unresolved_identifier, 2);
  expect_failure("++2", IntExpressionProblem::invalid_update_target, 0);
  expect_failure("1--", IntExpressionProblem::invalid_update_target, 1);
  expect_failure("1.0", IntExpressionProblem::unsupported_literal_type, 0);
  expect_failure("2 3", IntExpressionProblem::unsupported_token, 1);
  expect_failure("2 + absent", IntExpressionProblem::unresolved_identifier, 2);
  expect_failure("2+3z", IntExpressionProblem::unsupported_integer_constant, 2);
  expect_failure("1uz", IntExpressionProblem::unsupported_integer_constant, 0);
  expect_failure("1wb", IntExpressionProblem::unsupported_integer_constant, 0);
  expect_failure("9223372036854775808", IntExpressionProblem::unsupported_integer_constant, 0);
  expect_failure("08+1", IntExpressionProblem::invalid_integer_constant, 0);
  expect_failure("2+L'A'", IntExpressionProblem::unsupported_character_prefix, 2);
  expect_failure("u8'A'", IntExpressionProblem::unsupported_character_prefix, 0);
  expect_failure("u'A'", IntExpressionProblem::unsupported_character_prefix, 0);
  expect_failure("U'A'", IntExpressionProblem::unsupported_character_prefix, 0);
  expect_failure("'AB'", IntExpressionProblem::unsupported_multicharacter_constant, 0);
  expect_failure("'é'", IntExpressionProblem::unsupported_character_code_unit, 0);
  expect_failure(R"('\x{41}')", IntExpressionProblem::unsupported_character_spelling, 0);
  expect_failure(R"('\u0041')", IntExpressionProblem::unsupported_character_spelling, 0);
  expect_failure("'A'_tag", IntExpressionProblem::unsupported_character_spelling, 0);
  expect_failure(R"('\q')", IntExpressionProblem::invalid_character_constant, 0);

  constexpr ast::u32 depth_limit = 128;
  const auto chain = [](ast::u32 operations, std::string_view op = "+") {
    std::string text = "1";
    for (ast::u32 i = 0; i < operations; ++i) {
      text += op;
      text += '1';
    }
    return text;
  };
  const auto surround = [](std::string_view expression, ast::u32 levels) {
    std::string text(levels, '(');
    text += expression;
    text.append(levels, ')');
    return text;
  };
  const auto expect_width = [&](std::string_view source, ast::u32 width, std::string_view description) {
    const auto node = normalize(source);
    check(node != ast::NodeId::none && in.ast.width(node) == width, description);
  };

  constexpr auto full_width = 2 * depth_limit + 1;
  expect_width(chain(depth_limit, ","), full_width, "128 left-associated commas fit the expression budget");
  expect_failure(chain(depth_limit + 1, ","), IntExpressionProblem::nested_too_deeply, full_width);
  expect_failure(chain(4096, ","), IntExpressionProblem::nested_too_deeply, full_width);
  expect_failure("1," + surround("1", depth_limit), IntExpressionProblem::nested_too_deeply, 1);
  expect_width(chain(depth_limit), full_width, "128 flat additions retain their complete source range");
  expect_failure(chain(depth_limit + 1), IntExpressionProblem::nested_too_deeply, full_width);
  expect_failure(chain(4096), IntExpressionProblem::nested_too_deeply, full_width);
  expect_width(chain(depth_limit, ">>"), full_width, "128 shifts retain their complete source range");
  expect_failure(chain(depth_limit + 1, ">>"), IntExpressionProblem::nested_too_deeply, full_width);
  expect_failure("1<<" + surround("1", depth_limit), IntExpressionProblem::nested_too_deeply, 1);
  expect_width(chain(depth_limit, "=="), full_width, "conversion of comparison results adds no source nesting");
  expect_failure(chain(depth_limit + 1, "=="), IntExpressionProblem::nested_too_deeply, full_width);

  expect_width(chain(depth_limit, "&&"), full_width, "truth conversions add no source nesting");
  expect_failure(chain(depth_limit + 1, "||"), IntExpressionProblem::nested_too_deeply, full_width);
  const auto choices = chain(depth_limit, "?1:");
  expect_width(choices, 4 * depth_limit + 1, "128 right-associated choices retain their full range");
  expect_failure("1?1:" + choices, IntExpressionProblem::nested_too_deeply, 1);
  expect_failure("1?" + choices + ":0", IntExpressionProblem::nested_too_deeply, 1);
  std::string casts;
  for (ast::u32 i = 0; i < depth_limit; ++i) casts += "(int)";
  casts += "1";
  expect_width(casts, depth_limit * 3 + 1, "128 explicit casts retain their operand");
  expect_failure("(int)" + casts, IntExpressionProblem::nested_too_deeply, 0);
  expect_failure("~" + casts, IntExpressionProblem::nested_too_deeply, 0);
  const auto unary_chain = std::string(depth_limit, '!') + "1";
  expect_width(unary_chain, depth_limit + 1, "128 unary operations retain their source range");
  expect_failure("~" + unary_chain, IntExpressionProblem::nested_too_deeply, 0);
  expect_failure("1|" + unary_chain, IntExpressionProblem::nested_too_deeply, 1);
  expect_failure("!" + surround("1", depth_limit), IntExpressionProblem::nested_too_deeply, 0);
  expect_failure(std::string(4096, '~') + "1", IntExpressionProblem::nested_too_deeply, 0);

  // N3096 and N3220 §5.2.4.1 require at least 63 nested parenthesized expressions.
  expect_width(surround("1", 63), 127, "honor the translation minimum for nested parentheses");
  expect_width(surround("1", depth_limit), full_width, "128 parenthesized expressions fit by themselves");
  expect_failure(surround("1", depth_limit + 1), IntExpressionProblem::nested_too_deeply, 0);

  const auto mixed = surround(chain(depth_limit / 2), depth_limit / 2);
  expect_width(mixed, full_width, "64 binary and 64 parenthesized levels fit together");
  expect_failure(surround(mixed, 1), IntExpressionProblem::nested_too_deeply, 0);
  expect_failure(mixed + "+1", IntExpressionProblem::nested_too_deeply, full_width);
  expect_width("1+" + surround("1", depth_limit - 1), full_width, "the right operand can use the remaining depth");
  expect_failure("1+" + surround("1", depth_limit), IntExpressionProblem::nested_too_deeply, 1);

  // The 1023 operations add two levels per round. The deepest path has 20 levels.
  std::string balanced = "1";
  for (int level = 0; level < 10; ++level) balanced = "(" + balanced + "+" + balanced + ")";
  expect_width(balanced, 4093, "a large balanced expression keeps its full range after an over-limit expression");

  pp::Config c_config;
  c_config.standard = lex::SourceStandard::c23;
  auto& c_session = pp::configure(c_config);
  auto generic_input = [&](std::string_view source) {
    return pp::preprocess(c_session, std::format("return {};", source), "generic-expression.c");
  };

  // #3630. The unary operator ends before the next arithmetic operand.
  {
    const auto input = generic_input("2 * alignof(short) + 1U");
    ast::Builder builder(in);
    const auto result = parse(builder, input.region);
    check(input.diags.empty() && result, "parse a C alignment in arithmetic");
    if (result) {
      if (const auto sum = binary(builder.commit(result->node), ast::BinaryOp::add, 8, target.size_type)) {
        check(sum->rhs.at == 7, "addition follows the complete alignment and product");
        if (const auto product = binary(sum->lhs.id, ast::BinaryOp::mul, 6, target.size_type)) {
          literal(product->rhs.id, 2, target.size_type);
          check(product->rhs.at == 2 && in.ast.width(product->rhs.id) == 4,
                "alignment retains its own span within a product");
        }
      }
    }
  }
  const auto reject_alignment = [&](std::string_view source, IntExpressionProblem problem, ast::u32 offset) {
    const auto input = generic_input(source);
    ast::Builder builder(in);
    const auto result = parse(builder, input.region);
    check(input.diags.empty() && !result && result.error().problem == problem &&
          result.error().token == begin + offset, source);
  };
  reject_alignment("alignof const int", IntExpressionProblem::expected_alignof_open_paren, 1);
  reject_alignment("alignof(int", IntExpressionProblem::expected_alignof_close_paren, 3);
  reject_alignment("alignof()", IntExpressionProblem::invalid_alignof_type, 2);
  reject_alignment("alignof(unsigned float)", IntExpressionProblem::invalid_alignof_type, 3);
  reject_alignment("_Alignof(const void)", IntExpressionProblem::incomplete_alignof_type, 2);
  reject_alignment("_Alignof(value)", IntExpressionProblem::unsupported_alignof_operand, 2);

  // N3096 §6.5.1.1/2–4, N3220 §6.5.2.1/2–4. The selected arm is the only
  // committed child; the other result literals and the controller stay drafts.
  const auto selected = generic_input("_Generic(119u, int: 77, unsigned: 29u, default: 61)");
  const auto previous_literals = in.ast.size(ast::Nodes::index_of<ast::Literal>());
  ast::Builder generic_builder(in);
  const auto selection = parse(generic_builder, selected.region);
  check(selected.diags.empty() && selection && selection->type == ast::builtin(in, unsigned_int),
        "the generic selection retains the chosen unsigned result type");
  if (selection) {
    const auto node = generic_builder.commit(selection->node);
    check(in.ast.size(ast::Nodes::index_of<ast::Literal>()) == previous_literals + 1,
          "only the selected literal is reachable in the committed tree");
    if (in.ast.is<ast::Paren>(node)) {
      const auto result = in.ast.get<ast::Paren>(node);
      check(result.form == ast::GroupingForm::generic_selection &&
            in.ast.width(node) == 16 && result.operand.at == 10 &&
            result.info.type == ast::builtin(in, unsigned_int) && result.info.category == ast::ValueCategory::prvalue,
            "the wrapper spans the selection and locates its chosen arm");
      literal(result.operand.id, 29, unsigned_int);
    } else {
      check(false, "the selected expression uses the shared grouping node");
    }
  }

  const auto local_name = in.names.intern("value");
  const auto lookup = [&](ast::NameId name) -> std::expected<ast::u32, IntExpressionProblem> {
    if (name == local_name) return 3;
    return std::unexpected(IntExpressionProblem::unresolved_identifier);
  };
  const auto lvalue = generic_input("_Generic(4L, default: (value))");
  ast::Builder lvalue_builder(in);
  const auto local_selection = c23::analyze_int_expression(in, lvalue_builder, target, lvalue.region, begin,
      ast::u32(lvalue.region.tokens.size() - 2), c23::ResolveIntLocal{lookup});
  check(lvalue.diags.empty() && local_selection && local_selection->category == ast::ValueCategory::lvalue,
        "the selected parenthesized local remains an lvalue");
  if (local_selection && local_selection->category == ast::ValueCategory::lvalue) {
    const auto value = c23::convert_int_expression(lvalue_builder, *local_selection, int_type);
    const auto load_local = lvalue_builder.get<ast::ImplicitConversion>(value);
    const auto chosen = lvalue_builder.get<ast::Paren>(load_local.operand.id);
    check(chosen.form == ast::GroupingForm::generic_selection && chosen.operand.at == 6 &&
          lvalue_builder.get<ast::Paren>(chosen.operand.id).form == ast::GroupingForm::parenthesized,
          "the selection and the written parentheses keep distinct grouping forms");
    check(load_local.conversion == ast::ConversionKind::lvalue_to_rvalue && load_local.operand.at == 0 &&
          lvalue_builder.width(value) == 10, "load the selected object without changing the wrapper's span");
  }

  struct InvalidSelection {
    std::string_view source;
    IntExpressionProblem problem;
    ast::u32 offset;
  };
  constexpr std::array invalid{
      InvalidSelection{"_Generic 1", IntExpressionProblem::expected_generic_open_paren, 1},
      InvalidSelection{"_Generic(1 int: 7)", IntExpressionProblem::expected_generic_comma, 3},
      InvalidSelection{"_Generic(1, int 7)", IntExpressionProblem::expected_generic_colon, 5},
      InvalidSelection{"_Generic(1, int: 7", IntExpressionProblem::expected_generic_close_paren, 7},
      InvalidSelection{"_Generic(1u, int: 8, signed int: 13, default: 4)", IntExpressionProblem::duplicate_generic_type, 8},
      InvalidSelection{"_Generic(1, int: 5, default: 8, default: 13)", IntExpressionProblem::duplicate_generic_default, 12},
      InvalidSelection{"_Generic(1ULL, unsigned int: 5, int: 8)", IntExpressionProblem::unmatched_generic_type, 2},
      InvalidSelection{"_Generic(1, int: 5, unsigned int: absent)", IntExpressionProblem::unresolved_identifier, 11},
      InvalidSelection{"_Generic(1, void: 5, default: 7)", IntExpressionProblem::invalid_generic_type, 4},
      InvalidSelection{"_Generic(1, int *: 5, signed int *: 7)", IntExpressionProblem::duplicate_generic_type, 9},
      InvalidSelection{"_Generic(1, int[3]: 5, default: 7)", IntExpressionProblem::unsupported_generic_type, 4},
  };
  for (const auto& item : invalid) {
    const auto input = generic_input(item.source);
    ast::Builder invalid_builder(in);
    const auto result = parse(invalid_builder, input.region);
    check(input.diags.empty() && !result && result.error().problem == item.problem &&
          result.error().token == begin + item.offset, item.source);
  }

  // Each path consumes a level, including a discarded association. A large
  // draft must not evade the same bound by being unreachable after selection.
  for (const auto levels : {depth_limit - 1, depth_limit}) {
    const auto deep = std::string(levels, '!') + "1";
    for (const auto& text : {"_Generic(" + deep + ", int: 7)",
                             "_Generic(1, int: " + deep + ")",
                             "_Generic(1, int: 7, default: " + deep + ")"}) {
      const auto input = generic_input(text);
      ast::Builder builder(in);
      const auto result = parse(builder, input.region);
      if (levels == depth_limit)
        check(!result && result.error().problem == IntExpressionProblem::nested_too_deeply &&
              result.error().token == begin, text);
      else
        check(result.has_value(), text);
    }
  }
  return unit::result("c23.int_expression");
}
