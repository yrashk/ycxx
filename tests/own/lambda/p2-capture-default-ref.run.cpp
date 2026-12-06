// CHECKS: implicit-reference-capture reference-mutation
#include "../coverage-checks.h"
// θ step 2 (#280), spec-only: the capture-default `&` implicitly captures by reference each local entity
// the compound-statement odr-uses ([expr.prim.lambda.capture]).
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  int x = 3, y = 4;
  auto f = [&] { return x * 10 + y; };
  x = 1;
  y = 2;
  checks.fail_if("implicit-reference-capture", (f() != 12) ? true : false);
  auto set = [&](int v) { x = v; y = v + 1; };
  set(7);
  checks.fail_if("reference-mutation", (x != 7 || y != 8) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
