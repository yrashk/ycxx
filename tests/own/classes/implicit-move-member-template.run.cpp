// CHECKS: b-c-v c-c-v pass
#include "../coverage-checks.h"
// #2079, #244: the implicit move constructor of W moves its member with the member's constructor
// template, which beats the copy constructor for an xvalue ([class.copy.ctor]/14,
// [over.match.best]). Copies from lvalues select the defaulted copy constructor.
// EXIT: 0
int calls;
struct C { int v; C(int x) : v(x) {} C(const C&) = default; template <class T> C(T&& o) : v(o.v + 100) { ++calls; } };
struct W { C c; };
W pass(W w) { return w; }
using Coverage = ycxx_test::Checks<3>;

static int exercise(Coverage& checks) {
  W a{C(1)};
  W b(static_cast<W&&>(a));
  checks.fail_if("b-c-v", (b.c.v != 101 || calls != 1) ? true : false);
  W c(a);
  checks.fail_if("c-c-v", (c.c.v != 1 || calls != 1) ? true : false);
  checks.fail_if("pass", (pass(c).c.v != 101 || calls != 2) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
