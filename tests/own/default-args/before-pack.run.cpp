// CHECKS: f-result-1 f-result-7
#include "../coverage-checks.h"
// ι (#300), from the review:  a defaulted parameter before a trailing pack ([dcl.fct.default]/4, [temp.deduct.call]/1).
// EXIT: 0
template<class... Ts> int f(int a = 1, Ts... ts) { return a + sizeof...(ts); }
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) { checks.check("f-result-1", bool(f() == 1));
  checks.check("f-result-7", bool(f(5, 1, 2) == 7));
  return 0; }

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
