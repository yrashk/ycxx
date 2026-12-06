// CHECKS: o-p-x o-p-y z-x z-y
#include "../../coverage-checks.h"
// #306 [class.nest], [class.mem]: nested class as member type, parameter type and return type of the enclosing class.
class O {
public:
    struct P { int x, y; };
    P p;
    O() : p{1, 2} {}
    P get() const { return p; }
    void put(P q) { p = q; }
    P add(const P& a, P b) { return P{a.x + b.x, a.y + b.y}; }
    static P zero() { return P{0, 0}; }
};
using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
    O o;
    o.put(o.add(o.get(), O::P{10, 20}));
    O::P z = O::zero();
    checks.check("o-p-x", bool(o.p.x == 11));
    checks.check("o-p-y", bool(o.p.y == 22));
    checks.check("z-x", bool(z.x == 0));
    checks.check("z-y", bool(z.y == 0));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
