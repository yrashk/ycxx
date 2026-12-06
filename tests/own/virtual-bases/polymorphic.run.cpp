// CHECKS: expect-11 call-f a-a expect-85 expect-3 expect-43
#include "../coverage-checks.h"
// #1780 [class.virtual], [class.cdtor], Itanium C++ ABI §2.5.3, §5.1.4.2: overriders reached
// through a virtual base. A call through the virtual base's table goes through a virtual thunk,
// which reads its vcall offset. During construction and destruction of a base, its own overriders
// are called (the construction tables), and every destructor is reached through the virtual base.
// EXIT: 0
int trace[64];
int n;
void log(int v) { trace[n++] = v; }

struct A {
  int a = 1;
  A() { log(10 + f()); }
  virtual int f() { return 1; }
  virtual int g() { return 2; }
  virtual ~A() { log(20 + f()); }
};
struct B : virtual A {
  int b = 3;
  B() { log(30 + f()); }
  int f() override { return 3 + b - 3; }
  ~B() override { log(40 + f()); }
};
struct C : virtual A {
  int c = 4;
  C() { log(50 + g()); }
  int g() override { return c; }
  ~C() override { log(60 + g()); }
};
struct D : B, C {
  int d = 5;
  D() { log(70 + f() + g()); }
  int f() override { return d; }
  ~D() override { log(80 + f()); }
};

template <class... T> int expect(T... want) {
  const int w[] = {want...};
  if (int(sizeof...(want)) != n) return 1;
  for (int i = 0; i < n; ++i)
    if (trace[i] != w[i]) return 1;
  n = 0;
  return 0;
}

int call_f(A& a) { return a.f(); }
int call_g(A& a) { return a.g(); }
int through_b(B& b) { return b.f() * 10 + b.g(); }
int through_c(C& c) { return c.f() * 10 + c.g(); }

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  int r = 0;
  {
    D d;
    if (checks.fail_if("expect-11", bool(expect(11, 33, 54, 79)))) r |= 1;
    if (checks.fail_if("call-f", bool(call_f(d) != 5 || call_g(d) != 4 || through_b(d) != 54 || through_c(d) != 54))) r |= 2;
    A& a = d;
    if (checks.fail_if("a-a", bool(a.a != 1))) r |= 4;
  }
  if (checks.fail_if("expect-85", bool(expect(85, 64, 43, 21)))) r |= 8;
  {
    B b;
    if (checks.fail_if("expect-3", bool(expect(11, 33) || call_f(b) != 3 || call_g(b) != 2 || through_b(b) != 32))) r |= 16;
  }
  if (checks.fail_if("expect-43", bool(expect(43, 21)))) r |= 32;
  return r;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
