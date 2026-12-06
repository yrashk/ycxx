// CHECKS: f-result-3 f-result-4
#include "../coverage-checks.h"
// ζ f1 (#88), from the step's review: a conditional expression whose condition alone is
// value-dependent is value-dependent ([temp.dep.constexpr]), in a static_assert, a constexpr
// local and an array bound.
// EXIT: 0
template<int N> int f() {
  static_assert((N > 0 ? 1 : 0) == 1);
  constexpr int k = N > 2 ? 3 : 4;
  int a[N > 2 ? 3 : 4];
  a[0] = k;
  return a[0];
}
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  checks.fail_if("f-result-3", (f<5>() != 3) ? true : false);
  checks.fail_if("f-result-4", (f<1>() != 4) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
