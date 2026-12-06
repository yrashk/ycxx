// CHECKS: add5 c-result pick
#include "../coverage-checks.h"
// θ step 2 (#280), spec-only: a function with a deduced return type returns a closure object that is
// called after the function has returned; by-copy captures outlive the function's locals
// ([expr.prim.lambda.capture], [expr.prim.lambda.closure], [dcl.spec.auto.general]).
auto adder(int n) {
  return [n](int x) { return x + n; };
}
auto counter(int start) {
  return [start]() mutable { return start++; };
}
auto pick(int which) {
  int local = which * 2;
  return [=] { return local + which; };
}

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  auto add5 = adder(5);
  auto add7 = adder(7);
  checks.fail_if("add5", (add5(1) != 6 || add7(1) != 8) ? true : false);
  auto c = counter(3);
  c();
  checks.fail_if("c-result", (c() != 4) ? true : false);
  checks.fail_if("pick", (pick(4)() != 12) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
