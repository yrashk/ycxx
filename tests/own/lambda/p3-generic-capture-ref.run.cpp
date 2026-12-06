// CHECKS: total count acc
#include "../coverage-checks.h"
// θ step 3 (#281), spec-only: a generic lambda capturing by reference refers to the original variable
// from every specialization of its function call operator ([expr.prim.lambda.capture],
// [expr.prim.lambda.closure]).
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  long total = 0;
  auto acc = [&total](auto x) { total += x; return total; };
  acc(1);
  acc('\2');
  acc(30L);
  checks.fail_if("total", (total != 33) ? true : false);
  int count = 0;
  auto tick = [&](auto) { ++count; total = 0; };
  tick(1);
  tick('a');
  tick(&count);
  checks.fail_if("count", (count != 3 || total != 0) ? true : false);
  checks.fail_if("acc", (acc(5) != 5) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
