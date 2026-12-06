// CHECKS: expect-17 b-b expect-87 expect-4 expect-81 expect-14 expect-87-2 expect-3 expect-22
// CHECKS: n-value expect-87-3
#include "../coverage-checks.h"
// #1780 [class.base.init]/13, [class.dtor]/13, [class.mi]: a class with direct virtual bases
// constructs them first, in inheritance graph order, then its nonvirtual bases in declaration
// order, its members and its body; it destroys them in the reverse order. A mem-initializer names
// a virtual base, and a member's initializer and the body reach it through the vptr, which the
// constructor installs before the members (Itanium C++ ABI §2.5.2).
// EXIT: 0
int trace[64];
int n;
void log(int v) { trace[n++] = v; }

struct A {
  int a;
  A(int v = 1) : a(v) { log(10 + v); }
  A(const A& o) : a(o.a + 1) { log(90); }
  ~A() { log(20 + a); }
};
struct V {
  int v = 5;
  V() { log(30); }
  ~V() { log(40); }
};
struct X {
  int x = 2;
  X() { log(50); }
  ~X() { log(60); }
};
struct M {
  int m;
  M(int v) : m(v) { log(100 + v); }
  ~M() { log(200 + m); }
};
struct B : X, virtual A, virtual V {
  M first{1};
  int b;
  B() : A(7), b(a + x + v) { log(70); }
  B(int k) : b(k) { log(71); }
  ~B() { log(80 + a); }
};
// An implicit default, copy constructor and destructor.
struct C : virtual A {
  int c = 3;
};
struct Holder {
  int h = 9;
  B inner;
};

template <class... T> int expect(T... want) {
  const int w[] = {want...};
  if (int(sizeof...(want)) != n) return 1;
  for (int i = 0; i < n; ++i)
    if (trace[i] != w[i]) return 1;
  n = 0;
  return 0;
}

int sum(A& a, V& v) { return a.a * 100 + v.v; }

using Coverage = ycxx_test::Checks<11>;

static int exercise(Coverage& checks) {
  int r = 0;
  {
    B b;
    if (checks.fail_if("expect-17", bool(expect(17, 30, 50, 101, 70)))) r |= 1;
    if (checks.fail_if("b-b", bool(b.b != 7 + 2 + 5 || sum(b, b) != 705))) r |= 2;
  }
  if (checks.fail_if("expect-87", bool(expect(87, 201, 60, 40, 27)))) r |= 4;
  {
    B b(4);
    if (checks.fail_if("expect-4", bool(expect(11, 30, 50, 101, 71) || b.b != 4 || b.a != 1))) r |= 8;
  }
  if (checks.fail_if("expect-81", bool(expect(81, 201, 60, 40, 21)))) r |= 16;
  {
    Holder h;
    if (checks.fail_if("expect-14", bool(expect(17, 30, 50, 101, 70) || h.inner.b != 14 || h.h != 9))) r |= 32;
  }
  if (checks.fail_if("expect-87-2", bool(expect(87, 201, 60, 40, 27)))) r |= 64;
  {
    C c;
    C d = c;
    A& a = d;
    if (checks.fail_if("expect-3", bool(expect(11, 90) || c.c != 3 || d.c != 3 || a.a != 2))) r |= 128;
  }
  if (checks.fail_if("expect-22", bool(expect(22, 21)))) r |= 256;
  {
    B array[2];
    if (checks.fail_if("n-value", bool(n != 10 || array[1].b != 14 || sum(array[1], array[0]) != 705))) r |= 512;
    n = 0;
  }
  if (checks.fail_if("expect-87-3", bool(expect(87, 201, 60, 40, 27, 87, 201, 60, 40, 27)))) r |= 1024;
  return r;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
