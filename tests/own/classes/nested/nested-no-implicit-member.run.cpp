// CHECKS: e-x e-n-x
#include "../../coverage-checks.h"
// #306 [class.nest]/1: a nested class has no special relationship to the enclosing class's objects; it is a distinct type with its own object.
struct E {
    int x = 1;
    struct N { int x = 2; };
    N n;
};
static_assert(sizeof(E) == 2 * sizeof(int));
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) { E e; checks.check("e-x", bool(e.x == 1));
  checks.check("e-n-x", bool(e.n.x == 2));
  return 0; }

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
