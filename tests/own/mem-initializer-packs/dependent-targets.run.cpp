// CHECKS: d-a m-value-x f-x
#include "../coverage-checks.h"
// #1400: mem-initializers whose targets depend on a template parameter ([temp.dep.type],
// [class.base.init]): a base that is a template parameter, `B(x)`, and a member of dependent
// type initialized with two arguments, which is checked only once the type is known.
// EXIT: 0
struct A { int a; A(int x) : a(x) {} };
struct P { int x, y; P(int a, int b) : x(a), y(b) {} };
template<class B> struct D : B { int m; D(int x) : B(x), m(x + 1) {} };
template<class T> struct M { T value; M() : value(1, 2) {} };
template<class B> struct F : B { template<class... T> F(T... t) : B(t...) {} };
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  D<A> d(3);
  checks.fail_if("d-a", (d.a != 3 || d.m != 4) ? true : false);
  M<P> m;
  checks.fail_if("m-value-x", (m.value.x != 1 || m.value.y != 2) ? true : false);
  F<P> f(5, 6);
  checks.fail_if("f-x", (f.x != 5 || f.y != 6) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
