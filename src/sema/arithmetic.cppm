// Shared arithmetic primitives for C23 and C++26. Each caller checks
// operand eligibility, source spelling and diagnostic policy.
export module ycxx.sema.arithmetic;

import ycxx.ast;
import ycxx.lex;

export namespace ycxx::sema {

// N3096 §6.4.4.2 and [lex.fcon]. The lexer has already rounded the
// spelling. Never parse it again using the host floating environment.
constexpr ast::Bits128 floating_literal_bits(const lex::Literal& lit, ast::FloatFormat format) {
  if (format == ast::FloatFormat::x87_extended) return {lit.x87[0], lit.x87[1]};
  if (format == ast::FloatFormat::binary128) return {lit.binary128[0], lit.binary128[1]};
  return {lit.value, 0};
}

// N3096 §§6.3.1.2–5 and [conv.bool], [conv.integral], [conv.double],
// [conv.fpint]. Identity conversions are elided by the caller.
constexpr ast::ConversionKind arithmetic_conversion_kind(bool from_floating, bool to_floating, bool to_bool) {
  using enum ast::ConversionKind;
  if (to_bool) return boolean;
  if (from_floating && to_floating) return floating;
  return from_floating || to_floating ? floating_integral : integral;
}

}  // namespace ycxx::sema
