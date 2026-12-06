// CHECKS: direct-construction constructor-capture dependent-default copy-construction
// CHECKS: braced-construction
#include "../coverage-checks.h"
// Local classes (#117), spec-only: a local class with user-provided constructors (with a
// mem-initializer-list and a delegating constructor) and objects copied from it
// ([class.local], [class.ctor], [class.base.init], [class.copy.ctor]).
using Coverage = ycxx_test::Checks<5>;

int exercise(Coverage& checks) {
  struct V {
    int a;
    int b;
    V(int x, int y) : a(x), b(x + y) {}
    V(int x) : V(x, 100) {}
    V() : a(-1), b(-2) {}
  };
  V v(2, 3);
  checks.check("direct-construction", !(v.a != 2 || v.b != 5));
  V w = 7;
  checks.check("constructor-capture", !(w.a != 7 || w.b != 107));
  V d;
  checks.check("dependent-default", !(d.a != -1 || d.b != -2));
  V copy = v;
  copy.a = 9;
  checks.check("copy-construction", !(copy.a != 9 || copy.b != 5 || v.a != 2));
  V braced{4, 4};
  checks.check("braced-construction", !(braced.b != 8));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
