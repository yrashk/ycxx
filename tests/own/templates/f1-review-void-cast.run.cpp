// CHECKS: f-result g-result
#include "../coverage-checks.h"
// ζ f1 (#88), from the step's review: `T()` with T = void is a void prvalue, `T(x)` with a
// reference type binds it ([expr.type.conv]/2, [expr.cast]).
// EXIT: 0
template<class T> int f() { (T(), 3); return 3; }
template<class T> int g(int& x) { T r = T(x); r = 7; return x; }
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  checks.fail_if("f-result", (f<void>() != 3) ? true : false);
  int x = 1;
  checks.fail_if("g-result", (g<int&>(x) != 7) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
