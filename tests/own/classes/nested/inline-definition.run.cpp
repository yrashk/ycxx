// CHECKS: s-i-w s-i-twice
#include "../../coverage-checks.h"
// #306 [class.nest]/1, [class.mem]: a class defined in-class is a member; named S::In, aggregate-initialised, member functions in its body.
struct S {
    struct In {
        int w;
        int twice() const { return w * 2; }
        void set(int v) { w = v; }
    };
    In i;
};
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    S s{{5}};
    S::In a{7};
    checks.fail_if("s-i-w", (s.i.w != 5 || a.twice() != 14) ? true : false);
    s.i.set(9);
    checks.fail_if("s-i-twice", (s.i.twice() != 18) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
