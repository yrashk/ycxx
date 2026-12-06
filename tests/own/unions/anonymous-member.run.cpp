// CHECKS: a-n b-i c-n a-c-0 p-c-0 k-i x-n hidden m-a sizeof-s-12 sizeof-wide sizeof-two
// CHECKS: sizeof-s-4 z-n
#include "../coverage-checks.h"
// #1747: an anonymous union's members are named as the enclosing class's ([class.union.anon]/1):
// in its member functions, through `.` and `->`, in mem-initializers ([class.base.init]/2), and in
// offsetof. The union is an element of the class's aggregate initialization ([dcl.init.aggr]).
#include <stddef.h>
struct S {
  int n;
  union { int i; char c[4]; };
  int t;
  int get() const { return i; }
  void set(int v) { i = v; }
};
struct Ctor {
  int n;
  union { int i; float f; };
  Ctor() : n(1), i(2) {}
  explicit Ctor(float x) : n(3), f(x) {}
};
class Hidden {
  union { int secret; char raw[4]; };
public:
  Hidden() : secret(42) {}
  int get() const { return secret; }
};
struct Dmi { int k; union { int a = 5; int b; }; };
struct Wide { char c; union { double d; char x; }; char e; };
struct Two { union { short s; }; char m; union { long long l; char b[3]; }; };
S make() { return S{1, {2}, 3}; }
using Coverage = ycxx_test::Checks<14>;

static int exercise(Coverage& checks) {
  S a{1, {2}, 3};
  checks.fail_if("a-n", (a.n != 1 || a.i != 2 || a.t != 3 || a.get() != 2) ? true : false);
  S b{4, 5, 6};  // brace elision into the union's first member
  checks.fail_if("b-i", (b.i != 5 || b.t != 6) ? true : false);
  S c{};
  checks.fail_if("c-n", (c.n != 0 || c.i != 0 || c.t != 0) ? true : false);
  S d = a;
  d.c[0] = 9;
  a = d;
  checks.fail_if("a-c-0", (a.c[0] != 9 || make().i != 2) ? true : false);
  S* p = &a;
  p->set(11);
  checks.fail_if("p-c-0", (p->c[0] != 11 || a.i != 11) ? true : false);
  const S k{7, {8}, 9};
  checks.fail_if("k-i", (k.i != 8) ? true : false);
  Ctor x;
  Ctor y(1.5f);
  checks.fail_if("x-n", (x.n != 1 || x.i != 2 || y.n != 3 || y.f != 1.5f) ? true : false);
  checks.fail_if("hidden", (Hidden().get() != 42) ? true : false);
  Dmi m{};
  checks.fail_if("m-a", (m.a != 5) ? true : false);
  checks.fail_if("sizeof-s-12", (sizeof(S) != 12 || offsetof(S, i) != 4 || offsetof(S, c) != 4 || offsetof(S, t) != 8) ? true : false);
  checks.fail_if("sizeof-wide", (sizeof(Wide) != 24 || offsetof(Wide, d) != 8 || offsetof(Wide, x) != 8 || offsetof(Wide, e) != 16) ? true : false);
  checks.fail_if("sizeof-two", (sizeof(Two) != 16 || offsetof(Two, m) != 2 || offsetof(Two, l) != 8 || offsetof(Two, b) != 8) ? true : false);
  checks.fail_if("sizeof-s-4", (sizeof(S::i) != 4) ? true : false);
  S z{.n = 1, .i = 2, .t = 3};  // a designator naming a variant member ([dcl.init.aggr]/3.1)
  checks.fail_if("z-n", (z.n != 1 || z.i != 2 || z.t != 3) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
