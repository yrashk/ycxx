// CHECKS: b-m-v d-v f-t-v
#include "../../coverage-checks.h"
// [class.copy.ctor]/7 (#244): the implicit copy constructor of a class takes `X&` when a base or
// member can only be copied from a non-const lvalue, and copies through that subobject's copy.
struct M {
  int v = 0;
  M() {}
  M(M& o) : v(o.v + 1) {}
};
struct X { M m; X() {} };
struct Y : M { int k = 3; };
template <class T> struct Z { T t; };

using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  X a;
  {
    X b(a);
    checks.fail_if("b-m-v", (b.m.v != 1) ? true : false);
  }
  Y c;
  {
    Y d(c);
    checks.fail_if("d-v", (d.v != 1 || d.k != 3) ? true : false);
  }
  Z<M> e;
  {
    Z<M> f(e);
    checks.fail_if("f-t-v", (f.t.v != 1) ? true : false);
  }
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
