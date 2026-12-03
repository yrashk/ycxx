// [expr.const]: a static const array that is not constexpr is not usable in constant expressions,
// even with a constant initializer; only a const integral or enumeration variable is (#1901).
int f() {
  static const char src[] = "0123";
  static_assert(src[1] == '1');  //! error
  return src[0];
}
