// CHECKS: total sum
#include "../coverage-checks.h"
// θ step 2 (#280), spec-only: each evaluation of a lambda-expression creates a new closure object,
// initializing its copies from the current values ([expr.prim.lambda.general],
// [expr.prim.lambda.capture]).
template<class F> int call(F f) { return f(); }

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  int total = 0;
  for (int i = 0; i < 4; ++i) {
    auto f = [i] { return i * 10; };
    total += call(f);
  }
  checks.fail_if("total", (total != 60) ? true : false);
  int sum = 0;
  for (int i = 1; i <= 3; ++i) [&sum, i] { sum += i; }();
  checks.fail_if("sum", (sum != 6) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
