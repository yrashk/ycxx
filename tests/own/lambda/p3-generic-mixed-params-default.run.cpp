// CHECKS: middle-13 middle-3 middle-6 same
#include "../coverage-checks.h"
// θ step 3 (#281), spec-only (split from p3-generic-mixed-params): an ordinary parameter of a
// generic lambda with a default argument ([expr.prim.lambda.closure], [dcl.fct.default]).
// XFAIL: ycxx default arguments, #300
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  auto middle = [](char tag, auto x, int k = 10) { return tag + x + k; };
  checks.fail_if("middle-13", (middle('\1', 2) != 13) ? true : false);
  checks.fail_if("middle-3", (middle('\1', 2, 0) != 3) ? true : false);
  checks.fail_if("middle-6", (middle(1L, 2L, 3L) != 6) ? true : false);
  checks.fail_if("same", (!same<decltype(middle('\0', 1L)), long>::value) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
