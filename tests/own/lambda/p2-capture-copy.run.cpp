// CHECKS: copied-value multiple-copy-captures capture-before-mutation
#include "../coverage-checks.h"
// θ step 2 (#280), spec-only: a simple-capture without & captures by copy: the closure holds its own
// copy, initialized when the lambda-expression is evaluated, and later changes to the variable are not
// seen ([expr.prim.lambda.capture]).
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  int x = 5;
  auto get = [x] { return x; };
  x = 50;
  checks.fail_if("copied-value", (get() != 5) ? true : false);
  int a = 1, b = 2;
  auto sum = [a, b] { return a * 10 + b; };
  a = 7;
  b = 8;
  checks.fail_if("multiple-copy-captures", (sum() != 12) ? true : false);
  auto now = [x] { return x; };
  checks.fail_if("capture-before-mutation", (now() != 50) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
