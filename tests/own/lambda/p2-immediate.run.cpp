// CHECKS: nullary-immediate-call unary-immediate-call binary-immediate-call nested-immediate-call
#include "../coverage-checks.h"
// θ step 2 (#280), spec-only: a lambda-expression is a prvalue closure object that can be called right
// where it appears ([expr.prim.lambda.general], [expr.prim.lambda.closure], [expr.call]).
using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  checks.fail_if("nullary-immediate-call", ([] { return 7; }() != 7) ? true : false);
  checks.fail_if("unary-immediate-call", ([](int a) { return a * 3; }(4) != 12) ? true : false);
  checks.fail_if("binary-immediate-call", ([](int a, int b) { return a - b; }(10, 3) != 7) ? true : false);
  int r = [] () { return 40; }() + 2;
  checks.fail_if("nested-immediate-call", (r != 42) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
