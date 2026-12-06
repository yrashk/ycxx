// CHECKS: o-run i-get
#include "../../coverage-checks.h"
// #306 [class.mem]/[class.nest]: a member class declared in-class and defined later in the same class.
class O {
public:
    class I;
    class J { public: int v = 3; };
    class I { public: int get() const { return 40; } J j; };
    int run() { I i; return i.get() + i.j.v; }
};
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) { O o; O::I i; checks.check("o-run", bool(o.run() == 43));
  checks.check("i-get", bool(i.get() == 40));
  return 0; }

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
