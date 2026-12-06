// CHECKS: b-v w2-s-v copies
#include "../coverage-checks.h"
// ι (#300), from the review:  a copy constructor whose other parameters have defaults is the copy constructor
// ([class.copy.ctor]/1-2): it copies by itself and as a member's copy.
// EXIT: 0
int copies = 0;
struct S { int v; S(int v) : v(v) {} S(const S& o, int extra = 100) : v(o.v + extra) { ++copies; } };
struct W { S s; };
int take(S s) { return s.v; }
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  S a(1); S b = a; S c(a); int t = take(a);
  checks.fail_if("b-v", bool(b.v != 101 || c.v != 101 || t != 101 || copies != 3));
  W w1{S(1)}; W w2 = w1;
  checks.check("w2-s-v", bool(w2.s.v == 101));
  checks.check("copies", bool(copies == 4));
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
