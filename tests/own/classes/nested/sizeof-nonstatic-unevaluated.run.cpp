// CHECKS: n-a n-b e-n-c n-d n-f
#include "../../coverage-checks.h"
// #306 [class.nest] example, [expr.prim.id]: a non-static enclosing member names only in an unevaluated operand.
struct E {
    int i;
    char buf[13];
    struct N {
        int a = sizeof(i);
        int b = sizeof(buf);
        static const int c = sizeof(i);
        decltype(i) d = 5;
        int f() { return sizeof(buf); }
    };
};
using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
    E::N n;
    checks.check("n-a", bool(n.a == sizeof(int)));
    checks.check("n-b", bool(n.b == 13));
    checks.check("e-n-c", bool(E::N::c == sizeof(int)));
    checks.check("n-d", bool(n.d == 5));
    checks.check("n-f", bool(n.f() == 13));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
