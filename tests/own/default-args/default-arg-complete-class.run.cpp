// CHECKS: l-add-105 l-add-106 l-mode late-twice l-twice
#include "../coverage-checks.h"
// ι (#300): a default argument of a member function is a complete-class context: it can name a
// static data member, an enumerator and a static member function declared after the function
// in the class ([class.mem.general] (complete-class context), [dcl.fct.default]/1, /9).
// EXIT: 0
struct Late {
  int add(int n = step) { return base_value() + n; }
  int mode(int m = fast) { return m; }
  static int twice(int x = later()) { return 2 * x; }

  static int step;
  enum Mode { slow = 1, fast = 2 };
  static int later() { return 21; }
  int base_value() { return 100; }
};

int Late::step = 5;

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  Late l;
  checks.fail_if("l-add-105", (l.add() != 105) ? true : false);
  Late::step = 6;
  checks.fail_if("l-add-106", (l.add() != 106) ? true : false);
  checks.fail_if("l-mode", (l.mode() != 2) ? true : false);
  checks.fail_if("late-twice", (Late::twice() != 42) ? true : false);
  checks.fail_if("l-twice", (l.twice(1) != 2) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
