// CHECKS: add-102 add-103 add-111-l all-3 all-3-l
#include "../coverage-checks.h"
// θ step 3 (#281), spec-only: a generic lambda's copy captures are members of its closure type, shared
// by every specialization of its function call operator; later changes to the variable are not seen
// ([expr.prim.lambda.capture], [expr.prim.lambda.closure]).
using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  int base = 100;
  char off = 1;
  auto add = [base, off](auto x) { return base + off + x; };
  base = 0;
  checks.fail_if("add-102", (add(1) != 102) ? true : false);
  checks.fail_if("add-103", (add('\2') != 103) ? true : false);
  checks.fail_if("add-111-l", (add(10L) != 111L) ? true : false);
  auto all = [=](auto x) { return base * 10 + x; };
  base = 5;
  checks.fail_if("all-3", (all(3) != 3) ? true : false);
  checks.fail_if("all-3-l", (all(3L) != 3L) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
