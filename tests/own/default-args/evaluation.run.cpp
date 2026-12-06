// CHECKS: f-result-1 f-result-2 r-value-10 r-value-11 r-value-99
#include "../coverage-checks.h"
// ι (#300): default arguments are evaluated at each call, in the caller, before the function
// body. Only orders the language defines are checked: the operands of `&&`, `,` and `?:`, and
// separate statements ([dcl.fct.default]/9, [expr.call]/5, /7, [expr.log.and], [expr.comma],
// [expr.cond]).
// EXIT: 0
int counter = 0;
int seen_in_body = -1;
int tick() { return ++counter; }

int f(int x = tick()) {
  seen_in_body = counter;  // the default was evaluated before the body
  return x;
}
int read(int x = counter) { return x; }

using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  checks.fail_if("f-result-1", (f() != 1 || seen_in_body != 1) ? true : false);
  checks.fail_if("f-result-2", (!(f() == 2 && f() == 3)) ? true : false);      // left operand first
  int r = (counter = 10, read());             // the comma operator sequences the assignment first
  checks.fail_if("r-value-10", (r != 10) ? true : false);
  r = counter > 5 ? f() : f(0);
  checks.fail_if("r-value-11", (r != 11) ? true : false);
  r = f(99);
  checks.fail_if("r-value-99", (r != 99 || counter != 11) ? true : false);     // not evaluated when the argument is given
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
