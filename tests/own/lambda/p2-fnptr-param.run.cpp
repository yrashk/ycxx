// CHECKS: apply-result fold-result-10 fold-result-24 a-0
#include "../coverage-checks.h"
// θ step 2 (#280), spec-only: a captureless lambda passed where a parameter of pointer-to-function type
// is expected converts implicitly ([expr.prim.lambda.closure], [over.ics.user], [expr.call]).
int apply(int (*f)(int), int x) { return f(x); }
int fold(int (*op)(int, int), const int* a, int n) {
  int acc = a[0];
  for (int i = 1; i < n; ++i) acc = op(acc, a[i]);
  return acc;
}
void each(void (*f)(int&), int* a, int n) {
  for (int i = 0; i < n; ++i) f(a[i]);
}

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  checks.fail_if("apply-result", (apply([](int v) { return v + 5; }, 1) != 6) ? true : false);
  int a[4] = {1, 2, 3, 4};
  checks.fail_if("fold-result-10", (fold([](int x, int y) { return x + y; }, a, 4) != 10) ? true : false);
  checks.fail_if("fold-result-24", (fold([](int x, int y) { return x * y; }, a, 4) != 24) ? true : false);
  each([](int& r) { r = -r; }, a, 4);
  checks.fail_if("a-0", (a[0] != -1 || a[3] != -4) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
