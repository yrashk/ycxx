module ycxx.sema.binary_operator;

import std;
import ycxx.ast;
import ycxx.lex;
import ycxx.sema;

namespace ycxx::sema {

std::optional<CommonBinaryOperator> common_binary_operator(lex::Tk kind) {
  using lex::Tk;
  using Ordered = ast::OrderedOp;
  using Cpp = Sema::BinOp;
  using enum BinaryPrecedence;
  constexpr auto ordinary = [](BinaryPrecedence rank, Cpp op) consteval {
    return CommonBinaryOperator{rank, op, Sema::unsequenced_binary_op(op).value()};
  };
  // N3096 §§6.5.5–14, N3220 §§6.5.6–15, and C++ [expr.mul] through [expr.log.or].
  switch (kind) {
    case Tk::pipepipe: return CommonBinaryOperator{logical_or, Cpp::logical_or, Ordered::logical_or};
    case Tk::ampamp: return CommonBinaryOperator{logical_and, Cpp::logical_and, Ordered::logical_and};
    case Tk::pipe: return ordinary(bitwise_or, Cpp::bit_or);
    case Tk::caret: return ordinary(bitwise_xor, Cpp::bit_xor);
    case Tk::amp: return ordinary(bitwise_and, Cpp::bit_and);
    case Tk::equalequal: return ordinary(equality, Cpp::eq);
    case Tk::exclaimequal: return ordinary(equality, Cpp::ne);
    case Tk::less: return ordinary(relational, Cpp::lt);
    case Tk::lessequal: return ordinary(relational, Cpp::le);
    case Tk::greater: return ordinary(relational, Cpp::gt);
    case Tk::greaterequal: return ordinary(relational, Cpp::ge);
    // Reserve the rank without selecting C++ ordered shifts for C. The C
    // reader rejects both tokens until unsequenced shift lowering is available (#3505).
    case Tk::lessless: return CommonBinaryOperator{shift, Cpp::shl, std::monostate{}};
    case Tk::greatergreater: return CommonBinaryOperator{shift, Cpp::shr, std::monostate{}};
    case Tk::plus: return ordinary(additive, Cpp::add);
    case Tk::minus: return ordinary(additive, Cpp::sub);
    case Tk::star: return ordinary(multiplicative, Cpp::mul);
    case Tk::slash: return ordinary(multiplicative, Cpp::div);
    case Tk::percent: return ordinary(multiplicative, Cpp::rem);
    default: return std::nullopt;
  }
}

std::optional<Sema::AsgOp> assignment_operator(lex::Tk kind) {
  using lex::Tk;
  using A = Sema::AsgOp;
  // N3096 §6.5.16, N3220 §6.5.17.1, and C++ [expr.assign].
  switch (kind) {
    case Tk::equal: return A::assign;
    case Tk::starequal: return A::mul;
    case Tk::slashequal: return A::div;
    case Tk::percentequal: return A::rem;
    case Tk::plusequal: return A::add;
    case Tk::minusequal: return A::sub;
    case Tk::lesslessequal: return A::shl;
    case Tk::greatergreaterequal: return A::shr;
    case Tk::ampequal: return A::bit_and;
    case Tk::caretequal: return A::bit_xor;
    case Tk::pipeequal: return A::bit_or;
    default: return std::nullopt;
  }
}

}  // namespace ycxx::sema
