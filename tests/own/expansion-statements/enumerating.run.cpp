// CHECKS: inputs digits
#include "../coverage-checks.h"
// [stmt.expand]/6. A heterogeneous list gives each body its own type.
// The init-statement runs once before the bodies run in list order.
// XFAIL: ycxx expansion statements are unsupported (#325).
int inputs;
int base() { return ++inputs; }
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  int digits = 0;
  template for (int initial = base(); auto value : {true, 2, 'c'}) {
    if constexpr (__is_same(decltype(value), bool)) digits = digits * 10 + (value ? initial : 9);
    else if constexpr (__is_same(decltype(value), int)) digits = digits * 10 + value;
    else digits = digits * 10 + (value - 'a' + 1);
  }
  checks.fail_if("inputs", bool(inputs != 1));
  checks.fail_if("digits", bool(digits != 123));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
