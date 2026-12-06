// CHECKS: check-true check-false
#include "../coverage-checks.h"
// #740 [expr.cond], [expr.comma], [dcl.init], [class.copy.elision].
// EXIT: 0
struct Value { int n; };

int check(bool first) {
  int decisions = 0;
  Value selected = (++decisions, first) ? Value{19} : Value{31};
  if (decisions != 1 || selected.n != (first ? 19 : 31)) return 1;
  Value sequenced = (++decisions, Value{43});
  return decisions != 2 || sequenced.n != 43;
}

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) { checks.fail_if("check-true", bool(check(true)));
  checks.fail_if("check-false", bool(check(false)));
  return 0; }

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
