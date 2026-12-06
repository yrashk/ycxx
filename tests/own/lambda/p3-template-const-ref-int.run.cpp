// CHECKS: times-12 times-6-l times-10 same-3-l same-a nth
#include "../coverage-checks.h"
// θ step 3 (#281), spec-only: a template lambda `[]<class T>(const T& x, int n)` deduces T from the
// first argument only; the second, non-dependent parameter converts its argument to int
// ([expr.prim.lambda.closure], [temp.deduct.call], [temp.arg.explicit], [conv.integral]).
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };

struct Pt { int x; int y; };

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  auto times = []<class T>(const T& x, int n) { return x * n; };
  checks.fail_if("times-12", (times(3, 4) != 12) ? true : false);
  checks.fail_if("times-6-l", (times(3L, '\2') != 6L) ? true : false);
  checks.fail_if("times-10", (times('\5', 2L) != 10) ? true : false);
  checks.fail_if("same-3-l", (!same<decltype(times(3L, 1)), long>::value) ? true : false);
  checks.fail_if("same-a", (!same<decltype(times('a', 1)), int>::value) ? true : false);
  auto nth = []<class T>(const T& p, int n) { return n == 0 ? p.x : p.y; };
  Pt p{7, 8};
  checks.fail_if("nth", (nth(p, 0) != 7 || nth(p, 1L) != 8) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
