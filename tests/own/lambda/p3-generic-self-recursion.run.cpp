// CHECKS: fact-120 fact-1 fib sum
#include "../coverage-checks.h"
// θ step 3 (#281), spec-only: a generic lambda recurses by calling the closure object passed to it as an
// `auto` parameter; the explicit return type lets the recursive call be used before the return type
// would otherwise be deduced ([expr.prim.lambda.closure], [dcl.spec.auto.general], [temp.deduct.call]).
using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  auto fact = [](auto self, int n) -> int { return n < 2 ? 1 : n * self(self, n - 1); };
  checks.fail_if("fact-120", (fact(fact, 5) != 120) ? true : false);
  checks.fail_if("fact-1", (fact(fact, 1) != 1) ? true : false);
  auto fib = [](auto& self, int n) -> long { return n < 2 ? n : self(self, n - 1) + self(self, n - 2); };
  checks.fail_if("fib", (fib(fib, 10) != 55) ? true : false);
  auto sum = [](const auto& self, int n) {
    if (n == 0) return 0;
    return n + self(self, n - 1);
  };
  checks.fail_if("sum", (sum(sum, 4) != 10) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
