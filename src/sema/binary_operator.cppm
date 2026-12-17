export module ycxx.sema.binary_operator;

import std;
import ycxx.ast;
import ycxx.lex;
import ycxx.sema;

export namespace ycxx::sema {

// The C++ ranks also leave space for three-way comparison and member-pointer access.
enum class BinaryPrecedence : unsigned {
  logical_or = 1, logical_and, bitwise_or, bitwise_xor, bitwise_and, equality, relational,
  three_way, shift, additive, multiplicative, member_pointer,
};

struct CommonBinaryOperator {
  BinaryPrecedence precedence;
  Sema::BinOp cpp_op;
  std::variant<ast::BinaryOp, ast::OrderedOp, std::monostate> c_op;
};

// N3096 §6.5.3.3 and [expr.unary.op]. The operand constraints, promotions
// and final type of logical negation remain with the language action.
constexpr std::optional<ast::UnaryOp> arithmetic_prefix_operator(lex::Tk kind) {
  switch (kind) {
    case lex::Tk::plus: return ast::UnaryOp::plus;
    case lex::Tk::minus: return ast::UnaryOp::minus;
    case lex::Tk::exclaim: return ast::UnaryOp::not_;
    case lex::Tk::tilde: return ast::UnaryOp::compl_;
    default: return std::nullopt;
  }
}

// Common infix tokens, after language-specific lexing. The callers own operator semantics.
std::optional<CommonBinaryOperator> common_binary_operator(lex::Tk kind);

// Assignment tokens shared by C and C++. Each frontend checks the operands it admits.
std::optional<Sema::AsgOp> assignment_operator(lex::Tk kind);

}  // namespace ycxx::sema
