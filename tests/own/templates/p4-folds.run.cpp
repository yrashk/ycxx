// CHECKS: all any minus-right last shifts
#include "../coverage-checks.h"
// ζ p4 (#88): every form of fold-expression: unary right and left, binary right and left with
// an initial value, and the values of an empty fold over `&&`, `||` and `,`
// ([expr.prim.fold], [temp.variadic]).
// EXIT: 0
template<class... Ts> bool all(Ts... xs) { return (xs && ...); }
template<class... Ts> bool any(Ts... xs) { return (... || xs); }
template<class... Ts> int minus_right(Ts... xs) { return (xs - ... - 100); }
template<class... Ts> int minus_left(Ts... xs) { return (100 - ... - xs); }
template<class... Ts> int last(Ts... xs) { return (xs , ...); }
template<class... Ts> void none(Ts... xs) { (xs , ...); }
template<class... Ts> int shifts(Ts... xs) { return (1 << ... << xs); }
using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  checks.fail_if("all", (!all() || !all(1, 2) || all(1, 0)) ? true : false);
  checks.fail_if("any", (any() || !any(0, 3) || any(0, 0)) ? true : false);
  // 1 - (2 - (3 - 100)) = -98; ((100 - 1) - 2) - 3 = 94.
  checks.fail_if("minus-right", (minus_right(1, 2, 3) != -98 || minus_left(1, 2, 3) != 94) ? true : false);
  checks.fail_if("last", (last(4, 5, 6) != 6) ? true : false);
  none();
  checks.fail_if("shifts", (shifts(1, 2) != 8) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
