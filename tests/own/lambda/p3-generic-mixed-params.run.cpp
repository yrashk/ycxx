// CHECKS: scale-12 scale-10-l same
#include "../coverage-checks.h"
// θ step 3 (#281), spec-only: a generic lambda may mix `auto` parameters with ordinary ones; the
// ordinary parameters convert their arguments as for any function
// ([expr.prim.lambda.closure], [dcl.fct], [over.match.viable]).
template<class A, class B> struct same { static constexpr bool value = false; };
template<class A> struct same<A, A> { static constexpr bool value = true; };

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  auto scale = [](int n, auto x) { return n * x; };
  checks.fail_if("scale-12", (scale(3, 4) != 12) ? true : false);
  checks.fail_if("scale-10-l", (scale('\2', 5L) != 10L) ? true : false);
  checks.fail_if("same", (!same<decltype(scale(1, 5L)), long>::value) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
