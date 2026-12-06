// CHECKS: copy ref x-value mut all
#include "../coverage-checks.h"
// θ step 2 (#280), spec-only: capturing a variable of reference type by copy copies the referred-to
// object; capturing it by reference refers to that object ([expr.prim.lambda.capture]).
using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  int x = 1;
  int& r = x;
  auto copy = [r] { return r; };
  auto ref = [&r] { return r; };
  x = 2;
  checks.fail_if("copy", (copy() != 1) ? true : false);
  checks.fail_if("ref", (ref() != 2) ? true : false);
  auto set = [&r] { r = 3; };
  set();
  checks.fail_if("x-value", (x != 3) ? true : false);
  auto mut = [r]() mutable { r = 99; return r; };
  checks.fail_if("mut", (mut() != 99 || x != 3) ? true : false);
  auto all = [=] { return r; };
  x = 4;
  checks.fail_if("all", (all() != 3) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
