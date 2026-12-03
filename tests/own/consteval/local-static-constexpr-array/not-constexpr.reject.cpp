// [expr.const]: a static const array that is not constexpr is not usable in constant expressions,
// even with a constant initializer; only a const integral or enumeration variable is (#1901).
int f() {
  static const int ks[] = {3, 4};
  constexpr int n = [] { return ks[1]; }();  //! error
  return n;
}
