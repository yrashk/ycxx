// CHECKS: apply-result-12 apply-result-11 apply-result-0 twice counter call-const-result
#include "../coverage-checks.h"
// θ step 2 (#280), spec-only: closure objects passed by value and by reference to function templates
// whose template parameter deduces the closure type, and called there ([temp.deduct.call],
// [expr.prim.lambda.closure], [expr.call]).
template<class F> int apply(F f, int x) { return f(x); }
template<class F> int twice(F& f) { f(); return f(); }
template<class F> int callConst(const F& f, int a, int b) { return f(a, b); }

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  checks.fail_if("apply-result-12", (apply([](int v) { return v * 3; }, 4) != 12) ? true : false);
  int k = 10;
  checks.fail_if("apply-result-11", (apply([k](int v) { return v + k; }, 1) != 11) ? true : false);
  checks.fail_if("apply-result-0", (apply([&k](int v) { k = v; return 0; }, 77) != 0 || k != 77) ? true : false);
  auto counter = [n = 0]() mutable { return ++n; };
  checks.fail_if("twice", (twice(counter) != 2) ? true : false);
  checks.fail_if("counter", (counter() != 3) ? true : false);
  checks.fail_if("call-const-result", (callConst([](int a, int b) { return a - b; }, 9, 4) != 5) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
