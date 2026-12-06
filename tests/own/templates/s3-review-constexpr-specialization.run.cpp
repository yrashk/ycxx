// CHECKS: f-result-7 f-result-1
#include "../coverage-checks.h"
// ζ s3 (#88), from the step's review: an explicit specialization is constexpr as it is
// declared, not as its template is ([temp.expl.spec], [dcl.constexpr]).
// EXIT: 0
template<class T> int f(T) { return 1; }
template<> constexpr int f<int>(int) { return 7; }
static_assert(f(1) == 7);
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) { checks.check("f-result-7", bool(f(1) == 7));
  checks.check("f-result-1", bool(f('a') == 1));
  return 0; }

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
