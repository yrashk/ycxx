// CHECKS: classify-111 classify-112 classify-110 classify-23 classify-2 classify-0 classify-99
#include "../coverage-checks.h"
// #337 (ι): a case or default label is associated with the innermost enclosing switch
// ([stmt.switch]/2); break in an inner switch leaves only that switch.
// EXIT: 0
int classify(int a, int b) {
  int r = 0;
  switch (a) {
    case 1:
      switch (b) {
        case 1: r = 11; break;
        case 2: r = 12; break;
        default: r = 10;
      }
      r += 100;
      break;
    case 2:
      switch (b) {
        case 1: r = 21;
        case 2: r += 2;
      }
      break;
    default:
      switch (b) {
        default: r = 99;
      }
  }
  return r;
}

using Coverage = ycxx_test::Checks<7>;

static int exercise(Coverage& checks) {
  checks.fail_if("classify-111", (classify(1, 1) != 111) ? true : false);
  checks.fail_if("classify-112", (classify(1, 2) != 112) ? true : false);
  checks.fail_if("classify-110", (classify(1, 7) != 110) ? true : false);
  checks.fail_if("classify-23", (classify(2, 1) != 23) ? true : false);
  checks.fail_if("classify-2", (classify(2, 2) != 2) ? true : false);
  checks.fail_if("classify-0", (classify(2, 3) != 0) ? true : false);
  checks.fail_if("classify-99", (classify(5, 5) != 99) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
