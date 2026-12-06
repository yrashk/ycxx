// CHECKS: n-f n-sz
#include "../../coverage-checks.h"
// #306 [class.nest]/1, [basic.scope.class]: a member of the nested class hides the enclosing class's member of the same name.
struct E {
    static int v;
    typedef int T;
    struct N {
        static int v;
        typedef long T;
        int f() { return v; }
        int sz() { return sizeof(T); }
        int outer() { return E::v; }
    };
};
int E::v = 1;
int E::N::v = 2;
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    E::N n;
    checks.fail_if("n-f", (n.f() != 2 || n.outer() != 1) ? true : false);
    const int final_status = n.sz() == sizeof(long) ? 0 : 2;
    checks.check("n-sz", final_status == 0);
    return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
