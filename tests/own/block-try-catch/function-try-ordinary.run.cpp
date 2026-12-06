// CHECKS: protected-return handler-after-cleanup
#include "../coverage-checks.h"
// [except.pre], [except.ctor], [basic.scope.param]: the function handler sees its parameter
// after the protected block's local has been destroyed.
// REQUIRES: linux
// PARITY: #1930
struct Problem {
  int code;
};

struct Counted {
  int* count;
  ~Counted() { ++*count; }
};

void fail() { throw Problem{1}; }

int calculate(int argument, int& destroyed) try {
  Counted local{&destroyed};
  if (argument < 0) fail();
  return argument + 1;
} catch (...) {
  return -argument + destroyed;
}

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  int returned = 0;
  checks.fail_if("protected-return", calculate(4, returned) != 5 || returned != 1);
  int handled = 0;
  checks.fail_if("handler-after-cleanup", calculate(-9, handled) != 10 || handled != 1);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
