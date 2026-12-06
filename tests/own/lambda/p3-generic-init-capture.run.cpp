// CHECKS: f-result-9 f-result-11 f-result-9-l v-value g-result-b g-result-98-l
#include "../coverage-checks.h"
// θ step 3 (#281), spec-only: init-captures of a generic lambda, by copy and by reference, are usable
// from each specialization of its function call operator ([expr.prim.lambda.capture],
// [expr.prim.lambda.closure]).
using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  int v = 4;
  auto f = [k = v * 2, &r = v](auto x) { r += 1; return k + x; };
  checks.fail_if("f-result-9", (f(1) != 9) ? true : false);
  checks.fail_if("f-result-11", (f('\3') != 11) ? true : false);
  checks.fail_if("f-result-9-l", (f(1L) != 9L) ? true : false);
  checks.fail_if("v-value", (v != 7) ? true : false);
  auto g = [n = 'a'](auto x) { return n + x; };
  checks.fail_if("g-result-b", (g(1) != 'b') ? true : false);
  checks.fail_if("g-result-98-l", (g(1L) != 98L) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
