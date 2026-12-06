// CHECKS: y-f p-pointer n-f k-z
#include "../../coverage-checks.h"
// #1153 [temp.inst], [temp.expl.spec]: instantiating a dynamic specialization inside a class does
// not look past it: specializations declared later, and naming the class, are theirs.
// EXIT: 0

template <class T> struct S {
  virtual int f() { return 1; }
  T v;
};
template <> struct S<void> {
  int z;
};

struct D : S<int> {
  int f() override { return 4; }
};
template <> struct S<D> {
  virtual int f() { return 6; }
};
template <> struct S<D*> {
  int pointer = 7;
};
template <> int S<D**>::f() { return 8; }

struct E {
  S<int> s;
  enum K { a };
};
template <> struct S<E::K> {
  int z = 9;
};

using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  S<D> x;
  S<D>& y = x;
  S<D*> p;
  S<E::K> k;
  S<D**> m;
  S<D**>& n = m;
  checks.check("y-f", bool(y.f() == 6));
  checks.check("p-pointer", bool(p.pointer == 7));
  checks.check("n-f", bool(n.f() == 8));
  checks.check("k-z", bool(k.z == 9));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
