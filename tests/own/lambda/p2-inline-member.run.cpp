// CHECKS: sum-to g-area g-border
#include "../coverage-checks.h"
// θ step 2 (#280), spec-only: lambdas in an inline function and in member functions defined inside and
// outside the class ([expr.prim.lambda.closure], [dcl.inline], [class.mfct]).
inline int sumTo(int n) {
  int s = 0;
  auto add = [&s](int v) { s += v; };
  for (int i = 1; i <= n; ++i) add(i);
  return s;
}

struct Grid {
  int w;
  int h;
  int area() const { return [this] { return w * h; }(); }
  int border() const;
};

int Grid::border() const {
  auto side = [](int a) { return a > 0 ? a : 0; };
  return 2 * side(w) + 2 * side(h);
}

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  checks.fail_if("sum-to", (sumTo(4) != 10) ? true : false);
  Grid g{3, 4};
  checks.fail_if("g-area", (g.area() != 12) ? true : false);
  checks.fail_if("g-border", (g.border() != 14) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
