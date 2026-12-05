// #2597: a scoped enumeration is not an integral type ([basic.fundamental], [dcl.enum]), and the
// checked integer builtins refuse it as an operand, as Clang 23 does
// (docs/compatibility.toml, gnu-checked-overflow-scoped-enum-operand).
// XFAIL: gcc GCC 16.2 accepts a scoped enumeration operand.
enum class Scoped { a };

bool f(Scoped s) {
  int r = 0;
  return __builtin_sub_overflow(s, 1, &r);  //! error
}
