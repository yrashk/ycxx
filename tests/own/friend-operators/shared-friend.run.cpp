// CHECKS: a-value-35 a-value-6 a-value-9
#include "../coverage-checks.h"
// #1178, [class.friend]/6, [basic.scope.namespace]: one operator that two classes befriend, declared
// in one and defined in the other.
// EXIT: 0
namespace n {
class B;
class A {
    int v = 5;
    friend int operator*=(A&, const B&);
    friend int operator!(const A&);

public:
    friend int operator^=(const A&, const A&) { return 9; }
};
class B {
    int w = 7;
    friend int operator*=(A& a, const B& b) { return a.v * b.w; }
    friend int operator!(const A& a) { return a.v + 1; }
};
}
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
    n::A a;
    n::B b;
    checks.fail_if("a-value-35", ((a *= b) != 35) ? true : false);
    checks.fail_if("a-value-6", (!a != 6) ? true : false);
    checks.fail_if("a-value-9", ((a ^= a) != 9) ? true : false);
    return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
