// CHECKS: value-3 calls value-10
#include "../coverage-checks.h"
// ι (#94), spec-only: a namespace-scope variable whose initializer calls an ordinary function is
// dynamically initialized before main, and the function's side effects are visible in main
// ([basic.start.dynamic], [basic.start.static], [dcl.init.general]).
// STDOUT: fM
// EXIT: 0
extern "C" int putchar(int);

int calls;

int f() {
  putchar('f');
  ++calls;
  return 1;
}

int value = f() + 2;

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  putchar('M');
  putchar('\n');
  checks.fail_if("value-3", (value != 3) ? true : false);
  checks.fail_if("calls", (calls != 1) ? true : false);
  value = 10;
  checks.fail_if("value-10", (value != 10) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
