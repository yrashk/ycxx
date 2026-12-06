// CHECKS: explicit-object implicit-object static-overload
#include "../coverage-checks.h"
// #312: an overload set of explicit and implicit object member functions
// ([over.match.funcs.general]/4–5): their object parameters are compared as any parameters.
// XFAIL: ycxx a set that mixes explicit object member functions with others is not supported yet (#1791)
// EXIT: 0
struct S {
  int f(this S&) { return 1; }
  int f(int) const { return 2; }
  static int f(long, long) { return 3; }
};
int main() {
  S s;
  ycxx_test::Checks<3> checks;
  checks.check("explicit-object", s.f() == 1);
  checks.check("implicit-object", s.f(0) == 2);
  checks.check("static-overload", s.f(0L, 0L) == 3);
  checks.report();
  return checks.passed() ? 0 : 1;
}
