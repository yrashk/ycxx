module ycxx.c23.int_expression;

import std;
import ycxx.ast;
import ycxx.lex;
import ycxx.pp;
import ycxx.sema.binary_operator;
import ycxx.sema.integer_literal;
import ycxx.stack;

namespace ycxx::c23 {
namespace {

using ast::u32;
using lex::Tk;
using sema::BinaryPrecedence;

constexpr auto unsupported_infix_operators = std::array{
    Tk::question, Tk::equal, Tk::plusequal, Tk::minusequal, Tk::starequal, Tk::slashequal, Tk::percentequal,
    Tk::lesslessequal, Tk::greatergreaterequal, Tk::ampequal, Tk::caretequal, Tk::pipeequal, Tk::comma,
};

bool supported_ordinary_character_spelling(std::string_view spelling) {
  if (spelling.size() < 3 || spelling.front() != '\'' || spelling.back() != '\'') return false;
  const auto body = spelling.substr(1, spelling.size() - 2);
  if (body.size() == 1) return body.front() >= ' ' && body.front() <= '~';
  if (body.front() != '\\') return false;
  const char escape = body[1];
  // The shared lexer has already decoded and checked the spelling of this single unit.
  // Admit traditional escapes here, including undelimited octal and hexadecimal escapes.
  if (escape >= '0' && escape <= '7') return true;
  if (escape == 'x') return body.size() > 2 && body[2] != '{';
  return body.size() == 2 && std::string_view("'\"?\\abfnrtv").contains(escape);
}

using Expression = std::expected<IntExpression, IntExpressionError>;

class Parser {
public:
  Parser(ast::Interners& in, ast::Builder& builder, const ast::Target& target, const pp::Region& region,
         u32 begin, u32 end, std::optional<ResolveIntLocal> resolve)
      : in_(in), builder_(builder), target_(target), region_(region), pos_(begin), end_(end), resolve_(resolve) {}

  Expression run() {
    u32 depth = 0;
    auto expr = binary(depth);
    if (expr && pos_ != end_) return invalid_continuation();
    return expr;
  }

private:
  Tk kind() const { return pos_ == end_ ? Tk::eof : region_.tokens[pos_].kind; }

  std::unexpected<IntExpressionError> failure(IntExpressionProblem problem) const {
    return std::unexpected(IntExpressionError{pos_, problem});
  }

  std::unexpected<IntExpressionError> invalid_continuation() const {
    using enum IntExpressionProblem;
    if (sema::common_binary_operator(kind()) || std::ranges::contains(unsupported_infix_operators, kind()))
      return failure(unsupported_infix_operator);
    return failure(unsupported_token);
  }

  IntExpression integer_value(ast::Builtin builtin, ast::u64 value) {
    ++pos_;
    const auto type = ast::builtin(in_, builtin);
    const auto constant = ast::int_value(in_, target_, type, ast::Bits128{value, 0});
    const auto literal = builder_.add(ast::Literal{{type, ast::ValueCategory::prvalue, 0}, constant}, 1);
    return {literal, type};
  }

  Expression character_constant() {
    using enum IntExpressionProblem;
    const auto& literal = region_.literal(region_.tokens[pos_]);
    if (literal.encoding != lex::Encoding::ordinary) return failure(unsupported_character_prefix);
    if (literal.ud_suffix != lex::no_name) return failure(unsupported_character_spelling);
    if (literal.multichar) return failure(unsupported_multicharacter_constant);
    if (literal.value >= 0x80 ||
        std::ranges::any_of(literal.spelling, [](unsigned char byte) { return byte >= 0x80; }))
      return failure(unsupported_character_code_unit);
    if (literal.bad) return failure(invalid_character_constant);
    if (!supported_ordinary_character_spelling(literal.spelling)) return failure(unsupported_character_spelling);

    // An integer character constant has type int (N3096 §6.4.4.4/11,
    // N3220 §6.4.4.5/11). The shared lexer supplies the ordinary UTF-8 code unit.
    // Its admitted 7-bit values are unchanged by conversion from char to int
    // under either plain-char signedness.
    return integer_value(ast::Builtin::int_, literal.value);
  }

  // Bound the source tree traversed by recursive consumers even when parsing
  // a flat chain iteratively (#4071). Count a path, so balanced expressions can
  // be wide. Both drafts §5.2.4.1 require at least 63 parenthesized levels.
  static constexpr u32 max_depth = 128;

  Expression primary(u32& depth) {
    using enum IntExpressionProblem;
    switch (kind()) {
      case Tk::identifier: {
        if (pos_ + 1 < end_ && region_.tokens[pos_ + 1].kind == Tk::l_paren)
          return failure(unsupported_nested_call);
        if (!resolve_) return failure(unresolved_identifier);
        const auto name = in_.names.intern(region_.name(region_.tokens[pos_]));
        const auto index = (*resolve_)(name);
        if (!index) return failure(index.error());
        ++pos_;
        return int_local_designator(builder_, ast::builtin(in_, ast::Builtin::int_), *index);
      }
      case Tk::int_lit: {
        const auto& literal = region_.literal(region_.tokens[pos_]);
        if (literal.bad) return failure(invalid_integer_constant);
        if (literal.ud_suffix != lex::no_name || literal.overflow)
          return failure(unsupported_integer_constant);
        const auto candidates = sema::ordinary_integer_candidates(literal.int_suffix, literal.base == 10);
        const auto type = sema::select_integer_literal_type(target_, candidates, literal.value);
        if (!type) return failure(unsupported_integer_constant);
        return integer_value(*type, literal.value);
      }
      case Tk::l_paren: {
        if (stack::deep()) return failure(nested_too_deeply);
        const u32 begin = pos_++;
        auto inner = binary(depth);
        if (!inner) return inner;
        if (kind() == Tk::eof) return failure(expected_close_paren);
        if (kind() != Tk::r_paren) return invalid_continuation();
        ++pos_;
        if (++depth > max_depth)
          return std::unexpected(IntExpressionError{begin, nested_too_deeply});
        // Parentheses preserve the operand's value category (N3096 §6.5.1/6, N3220 §6.5.2/6).
        const ast::ExprInfo info{inner->type, inner->category, 0};
        return IntExpression{builder_.add(ast::Paren{info, {inner->node, 1}}, pos_ - begin), inner->type,
                             inner->category};
      }
      case Tk::char_lit: return character_constant();
      case Tk::float_lit:
      case Tk::string_lit:
      case Tk::kw_true:
      case Tk::kw_false:
      case Tk::kw_nullptr: return failure(unsupported_literal_type);
      case Tk::plus:
      case Tk::minus:
      case Tk::star:
      case Tk::amp:
      case Tk::tilde:
      case Tk::exclaim:
      case Tk::plusplus:
      case Tk::minusminus:
      case Tk::kw_sizeof:
      case Tk::kw_alignof: return failure(unsupported_unary_operator);
      case Tk::eof:
      case Tk::r_paren: return failure(expected_expression);
      default: return failure(unsupported_token);
    }
  }

  // The right operand can take a more tightly binding operator. The loop groups operators
  // of equal precedence on the left (N3096 §§6.5.5–6, 6.5.8–9, N3220 §§6.5.6–7, 6.5.9–10).
  Expression binary(u32& depth, unsigned minimum_precedence = std::to_underlying(BinaryPrecedence::equality)) {
    const u32 begin = pos_;
    auto left = primary(depth);
    if (!left) return left;
    while (const auto op = sema::common_binary_operator(kind())) {
      const auto precedence = std::to_underlying(op->precedence);
      if (precedence < minimum_precedence) break;
      const bool comparison = op->precedence == BinaryPrecedence::equality ||
                              op->precedence == BinaryPrecedence::relational;
      // This initial parser admits comparisons, addition, subtraction and multiplication.
      if (!comparison && op->precedence != BinaryPrecedence::additive && kind() != Tk::star) break;
      const u32 right_at = ++pos_;
      u32 right_depth = 0;
      auto right = binary(right_depth, precedence + 1);
      if (!right) return right;
      depth = 1 + std::max(depth, right_depth);
      if (depth > max_depth)
        return std::unexpected(IntExpressionError{right_at - 1, IntExpressionProblem::nested_too_deeply});
      // The unqualified int object operands and ordinary integer values always have a
      // common type (N3096 and N3220 §6.3.1.8). Read objects before converting to that type.
      const auto type = *ast::usual_arithmetic(in_, target_, left->type, right->type);
      const auto lhs = convert_int_expression(builder_, *left, type);
      const auto rhs = convert_int_expression(builder_, *right, type);
      const auto result_type = comparison ? ast::builtin(in_, ast::Builtin::bool_) : type;
      const ast::ExprInfo info{result_type, ast::ValueCategory::prvalue, 0};
      // The operands are unsequenced, and the shared signed lowering carries their overflow
      // contract (N3096 §6.5/3,5 and N3220 §6.5.1/3,5).
      const auto node = builder_.add(ast::Binary{info, std::get<ast::BinaryOp>(op->c_op), {lhs, 0}, {rhs, right_at - begin}},
                                     pos_ - begin);
      left = IntExpression{node, result_type};
      if (comparison) {
        // The predicate supplies 0 or 1. Give the C expression its int type before another
        // operation can use it (N3096 §§6.5.8/7, 6.5.9/4, N3220 §§6.5.9/7, 6.5.10/4).
        const auto int_type = ast::builtin(in_, ast::Builtin::int_);
        left = IntExpression{convert_int_expression(builder_, *left, int_type), int_type};
      }
    }
    return left;
  }

  ast::Interners& in_;
  ast::Builder& builder_;
  const ast::Target& target_;
  const pp::Region& region_;
  u32 pos_;
  u32 end_;
  std::optional<ResolveIntLocal> resolve_;
};

}  // namespace

std::expected<IntExpression, IntExpressionError> analyze_int_expression(
    ast::Interners& in, ast::Builder& builder, const ast::Target& target,
    const pp::Region& region, u32 begin, u32 end, std::optional<ResolveIntLocal> resolve) {
  const u32 eof_at = region.tokens.empty() ? 0 : u32(region.tokens.size() - 1);
  if (region.tokens.empty() || begin > end || end > eof_at)
    return std::unexpected(IntExpressionError{std::min(begin, eof_at), IntExpressionProblem::invalid_range});
  return Parser(in, builder, target, region, begin, end, resolve).run();
}

IntExpression int_local_designator(ast::Builder& builder, ast::QualType int_type, u32 index) {
  // An ordinary identifier designating an object is an lvalue (N3096 §6.5.1/3, N3220 §6.5.2/3).
  const auto ref = builder.add(ast::LocalRef{{int_type, ast::ValueCategory::lvalue, 0}, index}, 1);
  return {ref, int_type, ast::ValueCategory::lvalue};
}

ast::NodeId convert_int_expression(ast::Builder& builder, IntExpression from, ast::QualType to) {
  auto value = from.node;
  const auto width = builder.width(value);
  if (from.category == ast::ValueCategory::lvalue) {
    // The only admitted objects have plain int type (both drafts §6.3.2.1/2).
    value = builder.add(ast::ImplicitConversion{{from.type, ast::ValueCategory::prvalue, 0},
        ast::ConversionKind::lvalue_to_rvalue, ast::EntityId::none, {value, 0}}, width);
  }
  if (from.type == to) return value;
  return builder.add(ast::ImplicitConversion{{to, ast::ValueCategory::prvalue, 0},
      ast::ConversionKind::integral, ast::EntityId::none, {value, 0}}, width);
}

}  // namespace ycxx::c23
