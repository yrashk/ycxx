// CHECKS: f-result-3 f-result-4 g-result
#include "../coverage-checks.h"
// ζ f1 (#88), from the step's review: a non-type parameter's default that names an earlier
// parameter takes its argument ([temp.param], [temp.arg.nontype]).
// EXIT: 0
template<int M, int N = M> int f() { return N; }
template<long M, int N = M> int g() { return N; }
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  checks.fail_if("f-result-3", (f<3>() != 3) ? true : false);
  checks.fail_if("f-result-4", (f<3, 4>() != 4) ? true : false);
  checks.fail_if("g-result", (g<5L>() != 5) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
