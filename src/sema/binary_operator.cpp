module ycxx.sema.binary_operator;

import std;
import ycxx.ast;
import ycxx.lex;
import ycxx.sema;

namespace ycxx::sema {

std::optional<CommonBinaryOperator> common_binary_operator(lex::Tk kind) {
  using lex::Tk;
  using C = ast::BinaryOp;
  using Ordered = ast::OrderedOp;
  using Cpp = Sema::BinOp;
  using enum BinaryPrecedence;
  // N3096 §§6.5.5–14, N3220 §§6.5.6–15, and C++ [expr.mul] through [expr.log.or].
  switch (kind) {
    case Tk::pipepipe: return CommonBinaryOperator{logical_or, Cpp::logical_or, Ordered::logical_or};
    case Tk::ampamp: return CommonBinaryOperator{logical_and, Cpp::logical_and, Ordered::logical_and};
    case Tk::pipe: return CommonBinaryOperator{bitwise_or, Cpp::bit_or, C::bit_or};
    case Tk::caret: return CommonBinaryOperator{bitwise_xor, Cpp::bit_xor, C::bit_xor};
    case Tk::amp: return CommonBinaryOperator{bitwise_and, Cpp::bit_and, C::bit_and};
    case Tk::equalequal: return CommonBinaryOperator{equality, Cpp::eq, C::eq};
    case Tk::exclaimequal: return CommonBinaryOperator{equality, Cpp::ne, C::ne};
    case Tk::less: return CommonBinaryOperator{relational, Cpp::lt, C::lt};
    case Tk::lessequal: return CommonBinaryOperator{relational, Cpp::le, C::le};
    case Tk::greater: return CommonBinaryOperator{relational, Cpp::gt, C::gt};
    case Tk::greaterequal: return CommonBinaryOperator{relational, Cpp::ge, C::ge};
    // Reserve the rank without selecting C++ ordered shifts for C. The C
    // reader rejects both tokens until unsequenced shift lowering is available (#3505).
    case Tk::lessless: return CommonBinaryOperator{shift, Cpp::shl, std::monostate{}};
    case Tk::greatergreater: return CommonBinaryOperator{shift, Cpp::shr, std::monostate{}};
    case Tk::plus: return CommonBinaryOperator{additive, Cpp::add, C::add};
    case Tk::minus: return CommonBinaryOperator{additive, Cpp::sub, C::sub};
    case Tk::star: return CommonBinaryOperator{multiplicative, Cpp::mul, C::mul};
    case Tk::slash: return CommonBinaryOperator{multiplicative, Cpp::div, C::div};
    case Tk::percent: return CommonBinaryOperator{multiplicative, Cpp::rem, C::rem};
    default: return std::nullopt;
  }
}

}  // namespace ycxx::sema
