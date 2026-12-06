// CHECKS: acc-11 acc-13 acc-20 start calls copy
#include "../coverage-checks.h"
// θ step 3 (#281), spec-only: a mutable generic lambda's function call operator template is not const,
// and every specialization modifies the same copy members of the closure object
// ([expr.prim.lambda.closure], [expr.prim.lambda.capture]).
using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  int start = 10;
  auto acc = [start](auto x) mutable { start += x; return start; };
  checks.fail_if("acc-11", (acc(1) != 11) ? true : false);
  checks.fail_if("acc-13", (acc('\2') != 13) ? true : false);
  checks.fail_if("acc-20", (acc(7L) != 20) ? true : false);
  checks.fail_if("start", (start != 10) ? true : false);
  auto calls = [n = 0](auto) mutable { return ++n; };
  calls(1);
  calls('c');
  calls(&start);
  checks.fail_if("calls", (calls(0L) != 4) ? true : false);
  auto copy = calls;
  checks.fail_if("copy", (copy(1) != 5 || calls(1) != 5) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
