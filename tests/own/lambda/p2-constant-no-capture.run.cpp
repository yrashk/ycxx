// CHECKS: no-capture-constant no-capture-parameter no-capture-local-constant
#include "../coverage-checks.h"
// θ step 2 (#280), spec-only: a const integral variable with a constant initializer, or a constexpr
// variable, named in a lambda without odr-use need not be captured ([basic.def.odr],
// [expr.prim.lambda.capture], [expr.const]).
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  const int N = 5;
  constexpr int M = 7;
  constexpr long L = 9;
  auto f = [] { return N + M; };
  checks.fail_if("no-capture-constant", (f() != 12) ? true : false);
  auto g = [](int x) { return x * N - M; };
  checks.fail_if("no-capture-parameter", (g(2) != 3) ? true : false);
  auto h = [] { long a[M] = {}; return sizeof(a) / sizeof(a[0]) + L; };
  checks.fail_if("no-capture-local-constant", (h() != 16) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
