// CHECKS: pick-1 pick-101 pick-1001 pick-2 pick-102 pick-1002 inner-of-pick-is-separate
// CHECKS: f-result-11 g-result-21 f-result-12 g-result-22 addr-f-block addr-g-block
#include "../coverage-checks.h"
// ι (#291): static block variables with the same name in different blocks of one function, and
// in different functions, are distinct variables ([basic.scope.block]; no linkage,
// [basic.link]), each initialized once and keeping its own state.
// EXIT: 0
int pick(int which) {
  if (which == 0) {
    static int n = 0;
    return ++n;
  }
  if (which == 1) {
    static int n = 100;
    return ++n;
  }
  {
    static int n = 1000;
    {
      static int n = 5000;
      ++n;
    }
    return ++n;
  }
}

int inner_of_pick_is_separate() {
  // Not the 5000 above: a different function's block.
  static int n = 5000;
  return n;
}

int f() {
  static int n = 10;
  return ++n;
}

int g() {
  static int n = 20;
  return ++n;
}

int* addr_f_block() {
  static int n;
  return &n;
}

int* addr_g_block() {
  static int n;
  return &n;
}

using Coverage = ycxx_test::Checks<13>;

static int exercise(Coverage& checks) {
  checks.fail_if("pick-1", (pick(0) != 1) ? true : false);
  checks.fail_if("pick-101", (pick(1) != 101) ? true : false);
  checks.fail_if("pick-1001", (pick(2) != 1001) ? true : false);
  checks.fail_if("pick-2", (pick(0) != 2) ? true : false);
  checks.fail_if("pick-102", (pick(1) != 102) ? true : false);
  checks.fail_if("pick-1002", (pick(2) != 1002) ? true : false);
  checks.fail_if("inner-of-pick-is-separate", (inner_of_pick_is_separate() != 5000) ? true : false);
  checks.fail_if("f-result-11", (f() != 11) ? true : false);
  checks.fail_if("g-result-21", (g() != 21) ? true : false);
  checks.fail_if("f-result-12", (f() != 12) ? true : false);
  checks.fail_if("g-result-22", (g() != 22) ? true : false);
  checks.fail_if("addr-f-block", (addr_f_block() == addr_g_block()) ? true : false);
  *addr_f_block() = 3;
  checks.fail_if("addr-g-block", (*addr_g_block() != 0) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
