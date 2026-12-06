// CHECKS: s-snapshot s-m-50 s-scratch s-m-50-2
#include "../coverage-checks.h"
// θ step 2 (#280), spec-only: `[*this]` captures the object by copy: later changes to the object are
// not seen, and with `mutable` the copy can change while the object stays ([expr.prim.lambda.capture],
// [expr.prim.lambda.closure]).
struct S {
  int m;
  int snapshot() {
    auto f = [*this] { return m; };
    m = 50;
    return f();
  }
  int scratch() {
    auto f = [*this]() mutable { m += 1000; return m; };
    return f();
  }
};

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  S s{5};
  checks.fail_if("s-snapshot", (s.snapshot() != 5) ? true : false);
  checks.fail_if("s-m-50", (s.m != 50) ? true : false);
  checks.fail_if("s-scratch", (s.scratch() != 1050) ? true : false);
  checks.fail_if("s-m-50-2", (s.m != 50) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
