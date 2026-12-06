// CHECKS: trace-111 trace-110 trace-100 trace-11000 trace-11000-2 trace-11000-3 trace-10000
// CHECKS: trace-0 count-down-3 count-down-2 count-down-0
#include "../coverage-checks.h"
// #337 (ι): case and default labels do not alter the flow of control; without break, control
// falls through to the following statements ([stmt.switch]/6), and several labels may label
// one statement.
// EXIT: 0
int trace(int v) {
  int r = 0;
  switch (v) {
    case 1: r += 1;
    case 2: r += 10;
    case 3: r += 100;
      break;
    case 4:
    case 5:
    case 6: r += 1000;
    case 7: r += 10000;
  }
  return r;
}

int count_down(int n) {
  int hits = 0;
  switch (n) {
    case 3: ++hits;
    case 2: ++hits;
    case 1: ++hits;
    case 0: break;
  }
  return hits;
}

using Coverage = ycxx_test::Checks<11>;

static int exercise(Coverage& checks) {
  checks.fail_if("trace-111", (trace(1) != 111) ? true : false);
  checks.fail_if("trace-110", (trace(2) != 110) ? true : false);
  checks.fail_if("trace-100", (trace(3) != 100) ? true : false);
  checks.fail_if("trace-11000", (trace(4) != 11000) ? true : false);
  checks.fail_if("trace-11000-2", (trace(5) != 11000) ? true : false);
  checks.fail_if("trace-11000-3", (trace(6) != 11000) ? true : false);
  checks.fail_if("trace-10000", (trace(7) != 10000) ? true : false);
  checks.fail_if("trace-0", (trace(8) != 0) ? true : false);
  checks.fail_if("count-down-3", (count_down(3) != 3) ? true : false);
  checks.fail_if("count-down-2", (count_down(2) != 2) ? true : false);
  checks.fail_if("count-down-0", (count_down(0) != 0) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
