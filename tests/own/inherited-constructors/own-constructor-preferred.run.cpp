// CHECKS: implicit-default-preferred own-default-preferred own-template-preferred
#include "../coverage-checks.h"
// #308: [over.match.best.general]/2.7 prefers a constructor of the class to one it inherits when
// the parameters for the arguments have the same types: `D d;` is D's implicit default
// constructor, not `A(int = 4)`. A derived constructor template with the same template-head and
// parameters hides the base's ([namespace.udecl]/11).
struct A {
  int v;
  A(int x = 4) : v(x) {}
};
struct D : A {
  using A::A;
};
struct B : A {
  using A::A;
  B() : A(9) {}
};

struct P {
  int v;
  template <class T> P(T, int) : v(1) {}
};
struct Q : P {
  using P::P;
  template <class T> Q(T, int) : P(0, 0) { v = 2; }
};

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  D d;
  checks.fail_if("implicit-default-preferred", d.v != 4);
  B b;
  checks.fail_if("own-default-preferred", b.v != 9);
  Q q(1.0, 2);
  checks.fail_if("own-template-preferred", q.v != 2);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
