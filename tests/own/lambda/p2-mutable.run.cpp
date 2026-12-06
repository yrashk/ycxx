// CHECKS: count-1 count-2 n-value other count-3 all a-value
#include "../coverage-checks.h"
// θ step 2 (#280), spec-only: `mutable` makes the function call operator non-const, so the copies held by
// the closure can change; the captured variable stays as it was, and each closure object keeps its own
// state ([expr.prim.lambda.closure], [expr.prim.lambda.capture]).
using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  int n = 0;
  auto count = [n]() mutable { return ++n; };
  checks.fail_if("count-1", (count() != 1) ? true : false);
  checks.fail_if("count-2", (count() != 2) ? true : false);
  checks.fail_if("n-value", (n != 0) ? true : false);
  auto other = count;
  checks.fail_if("other", (other() != 3) ? true : false);
  checks.fail_if("count-3", (count() != 3) ? true : false);
  int a = 5;
  auto all = [=]() mutable { a *= 2; return a; };
  checks.fail_if("all", (all() != 10 || all() != 20) ? true : false);
  checks.fail_if("a-value", (a != 5) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
