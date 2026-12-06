// CHECKS: n-f n-g
#include "../../coverage-checks.h"
// #306 [class.mfct]/[basic.lookup.unqual]: a member of a nested class defined out of class finds enclosing-class names.
struct E {
    static const int k = 7;
    enum { Z = 2 };
    typedef short T;
    struct N { int f(); T g(); };
};
int E::N::f() { return k + Z; }
E::T E::N::g() { T t = 4; return t; }
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) { E::N n; checks.check("n-f", bool(n.f() == 9));
  checks.check("n-g", bool(n.g() == 4));
  return 0; }

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
