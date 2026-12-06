// CHECKS: x x-value
#include "../coverage-checks.h"
// [over.match.oper]/3, [over.ics.rank]/3.2.3: a member and a non-member operator are ranked as one
// set (#1851). An rvalue binds better to the non-member's `X&&` than to the member's `const&`
// implicit object parameter; an lvalue reaches only the member.
// EXIT: 0
struct X { int operator+(int) const & { return 1; } };
int operator+(X&&, int) { return 2; }
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  X x;
  checks.fail_if("x", (X{} + 1 != 2) ? true : false);
  checks.fail_if("x-value", (x + 1 != 1) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
