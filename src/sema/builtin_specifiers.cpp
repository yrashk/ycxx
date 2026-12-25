module ycxx.sema.builtin_specifiers;

import std;
import ycxx.ast;
import ycxx.lex;

namespace ycxx::sema {

bool BuiltinSpecifierCounts::add(lex::Tk kind) {
  using lex::Tk;
  switch (kind) {
    case Tk::kw_void: ++void_; return true;
    case Tk::kw_bool: ++bool_; return true;
    case Tk::kw_char: ++char_; return true;
    case Tk::kw_short: ++short_; return true;
    case Tk::kw_int: ++int_; return true;
    case Tk::kw_long: ++long_; return true;
    case Tk::kw_signed: ++signed_; return true;
    case Tk::kw_unsigned: ++unsigned_; return true;
    case Tk::kw_float: ++float_; return true;
    case Tk::kw_double: ++double_; return true;
    default: return false;
  }
}

std::expected<ast::Builtin, BuiltinSpecifierProblem> classify_builtin(const BuiltinSpecifierCounts& s) {
  using enum ast::Builtin;
  if (s.void_ > 1 || s.bool_ > 1 || s.char_ > 1 || s.short_ > 1 || s.int_ > 1 || s.long_ > 2 ||
      s.signed_ > 1 || s.unsigned_ > 1 || s.float_ > 1 || s.double_ > 1)
    return std::unexpected(BuiltinSpecifierProblem::repeated);

  // N3096 §6.7.2/2, N3220 §6.7.3.1/2, and C++ [dcl.type.general] / [dcl.type.simple].
  const auto size = s.size();
  if (size == 0 || s.sign() > 1) return std::unexpected(BuiltinSpecifierProblem::incompatible);
  if (s.void_ || s.bool_) {
    if (size == 1) return s.void_ ? void_ : bool_;
  } else if (s.float_ || s.double_) {
    if (size == 1) return s.float_ ? float_ : double_;
    if (size == 2 && s.long_ && s.double_) return long_double;
  } else if (s.char_) {
    if (size == 1 + s.sign()) return s.signed_ ? signed_char : s.unsigned_ ? unsigned_char : char_;
  } else if (s.short_) {
    if (!s.long_) return s.unsigned_ ? unsigned_short : short_;
  } else if (s.long_ == 1) {
    return s.unsigned_ ? unsigned_long : long_;
  } else if (s.long_ == 2) {
    return s.unsigned_ ? unsigned_long_long : long_long;
  } else {
    return s.unsigned_ ? unsigned_int : int_;
  }
  return std::unexpected(BuiltinSpecifierProblem::incompatible);
}

}  // namespace ycxx::sema
