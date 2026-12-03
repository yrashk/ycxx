// [expr.const], [expr.add]: reading past a block-scope constexpr array is not a constant
// expression (#1860).
int f() {
  constexpr int ks[] = {1, 2};
  static_assert(ks[2] == 0);  //! error
  return ks[0];
}
