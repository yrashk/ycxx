// CHECKS: i-f-7 o-i-g i-f-4
#include "../../coverage-checks.h"
// #306 [class.nest]/3, [class.mfct], [class.static.data]: out-of-class definitions of members of a nested class.
class O {
public:
    class I {
    public:
        I(int);
        int f() const;
        static int s;
        static int g(int);
        int v;
    };
};
O::I::I(int x) : v(x) {}
int O::I::f() const { return v + s; }
int O::I::s = 4;
int O::I::g(int a) { return a * s; }
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
    O::I i(3);
    checks.fail_if("i-f-7", (i.f() != 7) ? true : false);
    checks.fail_if("o-i-g", (O::I::g(5) != 20) ? true : false);
    O::I::s = 1;
    const int final_status = i.f() == 4 ? 0 : 3;
    checks.check("i-f-4", final_status == 0);
    return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
