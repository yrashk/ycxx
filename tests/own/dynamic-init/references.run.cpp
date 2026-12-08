// CHECKS: reference-identity reference-write
#include "../coverage-checks.h"
// ι (#94), spec-only: a namespace-scope reference bound by a non-constant initializer refers to
// what the function chose ([basic.start.dynamic], [dcl.init.ref]).
// EXIT: 0
int left = 1;
int right = 2;
int which;

int& pick() {
  ++which;
  return which == 1 ? right : left;
}

int& ref = pick();

using Coverage = ycxx_test::Checks<2>;

int exercise(Coverage& checks) {
  if (checks.fail_if("reference-identity", &ref != &right))
    return 1;
  ref = 20;
  if (checks.fail_if("reference-write", right != 20))
    return 2;
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status;
}
