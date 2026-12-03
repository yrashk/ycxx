// [dcl.constexpr]/10: a constexpr array's elements need constant initializers (#1860).
int g();
int f() {
  constexpr int ks[] = {1, g()};  //! error
  return ks[0];
}
