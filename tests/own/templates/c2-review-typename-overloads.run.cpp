// CHECKS: b-f-2 b-f-1 g-result
#include "../coverage-checks.h"
// ζ c2 (#88), from the step's review: `typename T::a` and `typename T::b` are distinct
// types, so members overload on them, and a function template's parameter of such a type is a
// non-deduced context ([temp.res.general]/5, [temp.deduct.type]/5).
// EXIT: 0
struct P { enum a { x = 1 }; enum b { y = 2 }; enum type { z = 3 }; };
template<class T> struct B { int f(typename T::a) { return 1; } int f(typename T::b) { return 2; } };
template<class T> int g(typename T::type v) { return v; }
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  B<P> b;
  checks.fail_if("b-f-2", (b.f(P::y) != 2) ? true : false);
  checks.fail_if("b-f-1", (b.f(P::x) != 1) ? true : false);
  checks.fail_if("g-result", (g<P>(P::z) != 3) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
