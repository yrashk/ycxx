// CHECKS: x-value read
#include "../coverage-checks.h"
// θ step 2 (#280), spec-only: a pointer captured by copy: the closure holds a copy of the pointer, through
// which the pointee can change even without `mutable` ([expr.prim.lambda.capture],
// [expr.prim.lambda.closure]).
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  int x = 1, y = 2;
  int* p = &x;
  auto write = [p](int v) { *p = v; };
  p = &y;
  write(10);
  checks.fail_if("x-value", (x != 10 || y != 2) ? true : false);
  auto read = [p] { return *p; };
  y = 20;
  checks.fail_if("read", (read() != 20) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
