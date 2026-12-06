// CHECKS: copy-initialization by-value-argument returned-value
#include "../coverage-checks.h"
// #308: inherited constructors are converting constructors of the derived class
// ([namespace.udecl]/3, [over.match.copy]/1.1), so copy-initialization, a by-value argument and
// a returned value convert through them.
struct A {
  int v;
  A(int x) : v(x) {}
};
struct D : A {
  using A::A;
};

int take(D d) { return d.v; }
D make() { return 6; }

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  D c = 4;
  checks.fail_if("copy-initialization", c.v != 4);
  checks.fail_if("by-value-argument", take(5) != 5);
  checks.fail_if("returned-value", make().v != 6);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
