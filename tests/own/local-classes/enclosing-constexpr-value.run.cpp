// CHECKS: sizeof-s s-scaled s-size
#include "../coverage-checks.h"
// Local classes (#117), spec-only: a local class may use the value of an enclosing constexpr
// automatic variable: the lvalue-to-rvalue conversion of a variable usable in constant
// expressions is not an odr-use ([basic.def.odr], [class.local], [expr.const]).
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  constexpr int n = 4;
  const int k = 6;
  struct S {
    int arr[n];
    int scaled(int x) const { return x * n + k; }
    static int size() { return n; }
  };
  S s{};
  checks.fail_if("sizeof-s", (sizeof(s.arr) != 4 * sizeof(int)) ? true : false);
  checks.fail_if("s-scaled", (s.scaled(2) != 14) ? true : false);
  checks.fail_if("s-size", (S::size() != 4) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
