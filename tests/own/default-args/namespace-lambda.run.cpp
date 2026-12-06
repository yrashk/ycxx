// CHECKS: explicit-default-override repeated-default-evaluation
#include "../coverage-checks.h"
// [dcl.fct.default], [expr.prim.lambda]: namespace lookup and evaluation at the call (#2210).
namespace defaults {
constexpr int value = 13;

constexpr int sum(int a = [] { return value; }(), int b = [n = value] { return n + 1; }());
constexpr int sum(int a, int b) { return a + b; }
constexpr int other(int a = [] { return value * 2; }()) { return a; }

int calls;
int next(int n = [] { return ++calls; }());
int next(int n) { return n; }
}

static_assert(defaults::sum() == 27);
static_assert(defaults::sum(1) == 15);
static_assert(defaults::other() == 26);

using Coverage = ycxx_test::Checks<2>;

int exercise(Coverage& checks) {
  if (checks.fail_if("explicit-default-override", defaults::next(8) != 8 || defaults::calls != 0))
    return 1;
  if (checks.fail_if("repeated-default-evaluation", defaults::next() != 1 || defaults::next() != 2))
    return 2;
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status;
}
