// CHECKS: twice-2 twice-42 again ref
#include "../coverage-checks.h"
// θ step 2 (#280), spec-only: a closure object stored in an `auto` variable, called several times and
// copied; a copy calls the same function call operator ([expr.prim.lambda.closure], [dcl.spec.auto]).
using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  auto twice = [](int v) { return v * 2; };
  checks.fail_if("twice-2", (twice(1) != 2) ? true : false);
  checks.fail_if("twice-42", (twice(21) != 42) ? true : false);
  auto again = twice;
  checks.fail_if("again", (again(5) != 10) ? true : false);
  auto const& ref = twice;
  checks.fail_if("ref", (ref(-3) != -6) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
