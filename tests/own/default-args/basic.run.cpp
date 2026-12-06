// CHECKS: one-11 one-3 three-4321 three-4303 three-4006 three-10 all-12 all-52 all-56 pick flag
// CHECKS: wide
#include "../coverage-checks.h"
// ι (#300): non-member functions with one and with several trailing default arguments, called
// with none, some and all of the defaulted arguments supplied; a supplied argument replaces the
// default, the omitted ones are taken from the defaults left to right ([dcl.fct.default]/1,
// [expr.call]/5).
// EXIT: 0
int one(int a, int b = 10) { return a + b; }
int three(int a, int b = 20, int c = 300, int d = 4000) { return a + b + c + d; }
int all(int a = 1, int b = 2) { return a * 10 + b; }
char pick(char c = 'z') { return c; }
bool flag(bool b = true) { return b; }
unsigned long wide(unsigned long x = 7ul) { return x; }

using Coverage = ycxx_test::Checks<12>;

static int exercise(Coverage& checks) {
  checks.fail_if("one-11", (one(1) != 11) ? true : false);
  checks.fail_if("one-3", (one(1, 2) != 3) ? true : false);
  checks.fail_if("three-4321", (three(1) != 4321) ? true : false);
  checks.fail_if("three-4303", (three(1, 2) != 4303) ? true : false);
  checks.fail_if("three-4006", (three(1, 2, 3) != 4006) ? true : false);
  checks.fail_if("three-10", (three(1, 2, 3, 4) != 10) ? true : false);
  checks.fail_if("all-12", (all() != 12) ? true : false);
  checks.fail_if("all-52", (all(5) != 52) ? true : false);
  checks.fail_if("all-56", (all(5, 6) != 56) ? true : false);
  checks.fail_if("pick", (pick() != 'z' || pick('a') != 'a') ? true : false);
  checks.fail_if("flag", (!flag() || flag(false)) ? true : false);
  checks.fail_if("wide", (wide() != 7ul || wide(9ul) != 9ul) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
