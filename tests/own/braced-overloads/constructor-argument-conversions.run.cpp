// CHECKS: p-v d-v h-v take
#include "../coverage-checks.h"
// #2474: list-initialization's constructor arguments convert by user-defined conversions, a
// converting constructor or a conversion function, as direct-initialization's do
// ([over.match.list]/1.2, [over.best.ics]/4 suppresses them only in its listed cases), for a
// constructor template's non-deduced parameter as for an ordinary constructor's.
// EXIT: 0
struct A { int v; A(int x) : v(x) {} };
struct Conv { operator A() const { return A(5); } };
struct Box { int v; template <class T> Box(T t, A a) : v(int(t) + a.v) {} };
struct Plain { int v; Plain(int t, A a) : v(t + a.v) {} };
struct Three { int v; Three(int t, A a) : v(t + a.v) {} Three(int, int, int) : v(0) {} };
struct Explicit { int v; explicit Explicit(int t, A a) : v(t + a.v) {} };
int take(Plain p) { return p.v; }
using Coverage = ycxx_test::Checks<4>;

static int exercise(Coverage& checks) {
  Box p(1, 2);
  Box b{1, 2};
  Box c = {1, 2};
  Plain d{1, 2};
  Plain e = {1, 2};
  Three f{1, 2};
  Explicit g{1, 2};
  Plain h{1, Conv{}};
  Box i{1, Conv{}};
  checks.fail_if("p-v", (p.v + b.v + c.v != 9) ? true : false);
  checks.fail_if("d-v", (d.v + e.v + f.v + g.v != 12) ? true : false);
  checks.fail_if("h-v", (h.v != 6 || i.v != 6) ? true : false);
  checks.fail_if("take", (take({4, 5}) != 9) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
