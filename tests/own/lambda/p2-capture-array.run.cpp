// CHECKS: copied-array-values referenced-array-values captured-array-extent
#include "../coverage-checks.h"
// θ step 2 (#280), spec-only: an array captured by copy is copied element by element; captured by
// reference it is the same array ([expr.prim.lambda.capture]).
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  int a[3] = {1, 2, 3};
  auto copy = [a] { return a[0] + a[1] + a[2]; };
  auto ref = [&a] { return a[0] + a[1] + a[2]; };
  a[0] = 10;
  checks.fail_if("copied-array-values", (copy() != 6) ? true : false);
  checks.fail_if("referenced-array-values", (ref() != 15) ? true : false);
  auto size = [a] { return sizeof(a); };
  checks.fail_if("captured-array-extent", (size() != 3 * sizeof(int)) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
