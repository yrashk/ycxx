// CHECKS: implicit-copy-capture copy-with-call-argument
#include "../coverage-checks.h"
// θ step 2 (#280), spec-only: the capture-default `=` implicitly captures by copy each local entity the
// compound-statement odr-uses ([expr.prim.lambda.capture]).
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  int x = 3, y = 4, unused = 9;
  auto f = [=] { return x * 10 + y; };
  x = 0;
  y = 0;
  checks.fail_if("implicit-copy-capture", (f() != 34) ? true : false);
  auto g = [=](int k) { return k + x + y + unused; };
  checks.fail_if("copy-with-call-argument", (g(1) != 10) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
