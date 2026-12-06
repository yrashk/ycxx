// CHECKS: copy-default-and-reference-override reference-mutation
// CHECKS: reference-default-and-copy-override
#include "../coverage-checks.h"
// θ step 2 (#280), spec-only: a capture-default with explicit captures of the other kind: `[=, &y]` and
// `[&, x]` ([expr.prim.lambda.capture]).
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  int x = 1, y = 2;
  auto f = [=, &y] { y += x; return x; };
  x = 10;
  checks.fail_if("copy-default-and-reference-override", (f() != 1 || y != 3) ? true : false);
  auto g = [&, x] { y = x; };
  x = 20;
  g();
  checks.fail_if("reference-mutation", (y != 10) ? true : false);
  int z = 0;
  auto h = [&, x, y] { z = x + y; };
  h();
  checks.fail_if("reference-default-and-copy-override", (z != 30) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
