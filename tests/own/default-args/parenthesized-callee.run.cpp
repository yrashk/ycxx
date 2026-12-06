// CHECKS: f-value a-value s-value
#include "../coverage-checks.h"
// ι (#300), from the review:  a parenthesized callee and unevaluated calls use the default arguments too ([expr.call]).
// EXIT: 0
int f(int x = 1) { return x; }
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) { decltype(f()) a = 2; unsigned long s = sizeof(f()); checks.check("f-value", bool((f)() == 1));
  checks.check("a-value", bool(a == 2));
  checks.check("s-value", bool(s == sizeof(int)));
  return 0; }

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
