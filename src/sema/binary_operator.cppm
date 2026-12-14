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

// Common infix tokens, after language-specific lexing. The callers own operator semantics.
std::optional<CommonBinaryOperator> common_binary_operator(lex::Tk kind);

}  // namespace ycxx::sema
