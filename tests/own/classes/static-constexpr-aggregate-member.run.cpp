// CHECKS: s-q-b r-a
#include "../coverage-checks.h"
// [class.static.data], [dcl.constexpr], [dcl.init.aggr] (#262)
// EXIT: 0
struct Pt { int a, b; };
struct S { static constexpr Pt q = Pt{7, 8}; };
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) { const Pt* r = &S::q; checks.check("s-q-b", bool(S::q.b == 8));
  checks.check("r-a", bool(r->a == 7));
  return 0; }

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
