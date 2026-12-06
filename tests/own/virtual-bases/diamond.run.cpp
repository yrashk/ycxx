// CHECKS: diamond-construction diamond-subobjects diamond-base-conversions diamond-destruction
// CHECKS: repeated-base-construction repeated-base-subobjects repeated-base-conversions
// CHECKS: repeated-base-destruction implicit-construction implicit-copy shared-virtual-base
// CHECKS: implicit-destruction default-virtual-base-construction default-virtual-base-destruction
#include "../coverage-checks.h"
// #1780 [class.base.init]/7, /13, [class.dtor]/13, [class.mi]: in a diamond and deeper
// hierarchies, the most derived class constructs and destroys each virtual base once, with its
// own mem-initializer; the bases between use their base-object constructors and destructors with
// sub-VTTs and install their tables from construction tables, so that a member initializer and
// the body of each reach the virtual bases through the vptr (Itanium C++ ABI §2.5.2, §2.6).
// EXIT: 0
int trace[128];
int n;
void log(int v) { trace[n++] = v; }

struct A {
  int a;
  A(int v = 1) : a(v) { log(10 + v); }
  A(const A& o) : a(o.a + 1) { log(9); }
  ~A() { log(20 + a); }
};
struct V : virtual A {
  int v;
  V() : A(2), v(a + 30) { log(30); }
  ~V() { log(40); }
};
struct X {
  int x = 4;
};
struct B : X, virtual V {
  int b;
  B() : b(a * 100 + v) { log(50); }
  ~B() { log(60); }
};
struct C : virtual A {
  int c;
  C() : A(5), c(a) { log(70); }
  C(int k) : C() {
    c += k;
    log(71);
  }
  ~C() { log(80 + c); }
};
struct D : B, C {
  int d;
  D() : C(100), d(b + c) { log(90); }
  ~D() { log(95); }
};
// `C` is a base twice: directly, and through `D` (the direct one cannot be named).
struct E : C, D {
  int e;
  E() : A(7), e(D::d + 1) { log(99); }
};
// Implicit constructors and destructors.
struct F : virtual A {
  int f = 6;
};
struct G : F, C {
  int g = 8;
};

template <class... T> int expect(T... want) {
  const int w[] = {want...};
  const int count = n;
  n = 0;
  if (int(sizeof...(want)) != count) return 1;
  for (int i = 0; i < count; ++i)
    if (trace[i] != w[i]) return 1;
  return 0;
}

int through(A& a, V& v, C& c) { return a.a * 10000 + (v.v - a.a) * 100 + c.c; }

using Coverage = ycxx_test::Checks<14>;

static int exercise(Coverage& checks) {
  int r = 0;
  {
    D d;
    if (checks.fail_if("diamond-construction", expect(11, 30, 50, 70, 71, 90) != 0)) r |= 1;
    if (checks.fail_if("diamond-subobjects", d.a != 1 || d.v != 31 || d.b != 131 || d.c != 101 || d.d != 232 || d.x != 4)) r |= 2;
    if (checks.fail_if("diamond-base-conversions", through(d, d, d) != 13101)) r |= 4;
  }
  if (checks.fail_if("diamond-destruction", expect(95, 181, 60, 40, 21) != 0)) r |= 8;
  {
    E e;
    if (checks.fail_if("repeated-base-construction", expect(17, 30, 70, 50, 70, 71, 90, 99) != 0)) r |= 16;
    D& second = e;
    if (checks.fail_if("repeated-base-subobjects", second.c != 107 || second.b != 737 || e.e != 845 || e.a != 7)) r |= 32;
    if (checks.fail_if("repeated-base-conversions", through(e, e, second) != 73107)) r |= 64;
  }
  if (checks.fail_if("repeated-base-destruction", expect(95, 187, 60, 87, 40, 27) != 0)) r |= 128;
  {
    G g;
    if (checks.fail_if("implicit-construction", expect(11, 70) || g.a != 1 || g.f != 6 || g.c != 1 || g.g != 8)) r |= 256;
    G h = g;
    if (checks.fail_if("implicit-copy", expect(9) || h.a != 2 || h.f != 6 || h.c != 1 || h.g != 8)) r |= 512;
    A& a = h;
    C& c = h;
    if (checks.fail_if("shared-virtual-base", a.a != 2 || c.a != 2 || c.c != 1)) r |= 1024;
  }
  if (checks.fail_if("implicit-destruction", expect(81, 22, 81, 21) != 0)) r |= 2048;
  {
    B b;
    // As the most derived object, B default-initializes A. V's initializer for A is ignored.
    if (checks.fail_if("default-virtual-base-construction", expect(11, 30, 50) || b.b != 131 || b.v != 31)) r |= 4096;
  }
  if (checks.fail_if("default-virtual-base-destruction", expect(60, 40, 21) != 0)) r |= 8192;
  return r;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return (status || !checks.passed()) ? 1 : 0;
}
