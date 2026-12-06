// CHECKS: j-f j-g
#include "../../coverage-checks.h"
// #306 [basic.scope.hiding]/2: in a nested class, an enclosing class's static data member hides
// a member class of the same name; `struct I` still names the class.
struct O {
  struct I { char c[8]; };
  static const int I = 4;
  struct J {
    int f() const { return sizeof(I); }
    int g() const { return sizeof(struct I); }
  };
};

using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
  O::J j;
  checks.check("j-f", bool(j.f() == sizeof(int)));
  checks.check("j-g", bool(j.g() == 8));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
