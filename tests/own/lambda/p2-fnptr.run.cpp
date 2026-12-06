// CHECKS: f-result g-result v-value p-result-11 p-result-12
#include "../coverage-checks.h"
// θ step 2 (#280), spec-only: the closure type of a lambda without a lambda-capture has a conversion
// function to pointer to function with the same parameter and return types; calling the pointer has the
// effect of calling the closure ([expr.prim.lambda.closure], [conv]).
using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  int (*f)(int) = [](int x) { return x * x; };
  checks.fail_if("f-result", (f(7) != 49) ? true : false);
  long (*g)(int, int) = [](int a, int b) -> long { return a + b; };
  checks.fail_if("g-result", (g(2, 3) != 5) ? true : false);
  void (*h)(int&) = [](int& r) { r = 8; };
  int v = 0;
  h(v);
  checks.fail_if("v-value", (v != 8) ? true : false);
  auto l = [] { return 11; };
  int (*p)() = l;
  checks.fail_if("p-result-11", (p() != 11) ? true : false);
  p = [] { return 12; };
  checks.fail_if("p-result-12", (p() != 12) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
