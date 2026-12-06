// CHECKS: classify-4 classify-8 classify-negative-9 a-value
#include "../coverage-checks.h"
// #337 (ι): a switch statement with an init-statement ([stmt.switch]/3, C++17): the declared name
// is in scope in the condition and the body.
// EXIT: 0
int counter = 0;
int bump() { return ++counter; }

int classify(int x) {
  switch (int y = x * 3; y) {
    case 3: return y + 1;
    case 6: return y + 2;
    default: return -y;
  }
}

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  checks.fail_if("classify-4", (classify(1) != 4) ? true : false);
  checks.fail_if("classify-8", (classify(2) != 8) ? true : false);
  checks.fail_if("classify-negative-9", (classify(3) != -9) ? true : false);

  switch (bump(); counter) {
    case 1: break;
    default: return 4;
  }

  switch (int a = 5; int b = a - 3) {
    case 2:
      checks.fail_if("a-value", (a != 5 || b != 2) ? true : false);
      break;
    default:
      return 6;
  }
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
