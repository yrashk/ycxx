// CHECKS: r-result s-result t twice p-value p-value-q
#include "../coverage-checks.h"
// ι (#313): a reference to function bound to an overload set selects the member of the target
// type; a call through the reference calls it ([over.over], [dcl.init.ref], [expr.call]).
// EXIT: 0
int f(int x) { return x + 1; }
int f(long x) { return static_cast<int>(x) + 100; }
int f(int x, int y) { return x * y; }

int twice(int (&fn)(int), int v) { return fn(fn(v)); }

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  int (&r)(int) = f;
  int (&s)(long) = f;
  int (&t)(int, int) = (f);
  checks.fail_if("r-result", (r(1) != 2) ? true : false);
  checks.fail_if("s-result", (s(1) != 101) ? true : false);
  checks.fail_if("t", (t(3, 4) != 12) ? true : false);
  // A reference parameter is a target too.
  checks.fail_if("twice", (twice(f, 5) != 7) ? true : false);
  // The reference and a pointer obtained from it denote the same function.
  int (*p)(int) = r;
  checks.fail_if("p-value", (p != &r) ? true : false);
  int (*q)(int) = f;
  checks.fail_if("p-value-q", (p != q) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
