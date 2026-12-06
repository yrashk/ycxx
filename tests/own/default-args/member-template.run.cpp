// CHECKS: s-f-13 s-f-16 s-g p-v q-v
#include "../coverage-checks.h"
// ι (#300): non-dependent default arguments of member function and constructor templates ([dcl.fct.default],
// [temp.mem], [temp.deduct.call]/1).
// EXIT: 0
struct S {
  int base = 10;
  template <class T> int f(T x, int n = 2) { return base + x + n; }
  template <class T> static int g(T x, int n = 3) { return x * n; }
};
struct P {
  int v;
  template <class T> P(T x, int k = 4) : v(x + k) {}
};
using Coverage = ycxx_test::Checks<5>;

static int exercise(Coverage& checks) {
  S s;
  checks.fail_if("s-f-13", (s.f(1) != 13) ? true : false);
  checks.fail_if("s-f-16", (s.f(1, 5) != 16) ? true : false);
  checks.fail_if("s-g", (S::g(2) != 6) ? true : false);
  P p(1);
  checks.fail_if("p-v", (p.v != 5) ? true : false);
  P q = 2;  // a converting constructor template, the rest defaulted
  checks.fail_if("q-v", (q.v != 6) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
