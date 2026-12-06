// CHECKS: c-sum c-again
#include "../../coverage-checks.h"
// #306 [class.nest]/1: A::B::C doubly nested, lookup through both enclosing classes, out-of-class members.
struct A {
    static int a;
    struct B {
        static int b;
        struct C {
            int c;
            int sum() const { return a + b + c; }
            int again() const;
        };
        C make(int x) { return C{x}; }
    };
};
int A::a = 1;
int A::B::b = 10;
int A::B::C::again() const { return sum() * 2; }
using Coverage = ycxx_test::Checks<2>;

static int exercise(Coverage& checks) {
    A::B bb;
    A::B::C c = bb.make(100);
    checks.check("c-sum", bool(c.sum() == 111));
    checks.check("c-again", bool(c.again() == 222));
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
