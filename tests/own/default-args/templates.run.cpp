// CHECKS: f-result-6 f-result-8 f-result-15-l f-result-3-l count-11 count-1 first-2 first-6
#include "../coverage-checks.h"
// ι (#300): a function template with a default argument of a non-dependent type, called with
// and without it. A parameter that gets no argument takes no part in deduction, and the default
// is used in each specialization ([dcl.fct.default]/1, [temp.deduct.call]/1, [temp.inst]).
// EXIT: 0
template<class T> T f(T x, int n = 3) { return x * n; }

template<class T> int count(T, int base = 10) { return base + static_cast<int>(sizeof(T)); }

template<class T, class U> T first(T a, U, int k = 1) { return a + k; }

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  checks.fail_if("f-result-6", (f(2) != 6) ? true : false);
  checks.fail_if("f-result-8", (f(2, 4) != 8) ? true : false);
  checks.fail_if("f-result-15-l", (f(5L) != 15L) ? true : false);
  checks.fail_if("f-result-3-l", (f<long>(1) != 3L) ? true : false);
  checks.fail_if("count-11", (count('a') != 11) ? true : false);
  checks.fail_if("count-1", (count('a', 0) != 1) ? true : false);
  checks.fail_if("first-2", (first(1, 'x') != 2) ? true : false);
  checks.fail_if("first-6", (first(1, 'x', 5) != 6) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
