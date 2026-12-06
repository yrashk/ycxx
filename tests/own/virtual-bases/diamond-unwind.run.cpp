// CHECKS: thrown-4 thrown-5 thrown-6 thrown-7 expect-13 expect-110
#include "../coverage-checks.h"
// #1780 [except.ctor]/3, /4: when an initializer or a delegating constructor's body throws, the
// constructed base subobjects with virtual bases are destroyed by their base-object destructors,
// which leave the virtual bases to the most derived class's cleanup (Itanium C++ ABI §2.6.1).
// REQUIRES: linux
// PARITY: #1930
// EXIT: 0
int trace[64];
int n;
void log(int v) { trace[n++] = v; }
struct Problem {
  int code;
};
int thrown;
int thrower(int k) {
  if (k) {
    thrown = k;
    throw Problem{k};
  }
  return 0;
}

struct A {
  int a;
  A(int v = 1) : a(v) { log(10 + v); }
  ~A() { log(20 + a); }
};
struct B : virtual A {
  int b;
  B() : b(2) { log(30); }
  ~B() { log(40); }
};
struct C : virtual A {
  int c;
  C(int k) : c(thrower(k)) { log(50); }
  ~C() { log(60); }
};
struct D : B, C {
  int d;
  D(int k, int late) : C(k), d(thrower(late)) { log(70); }
  ~D() { log(80); }
};
// A delegating constructor whose body throws destroys the object it delegated for.
struct F : virtual A {
  F() { log(100); }
  F(int k) : F() { thrower(k); }
  ~F() { log(110); }
};
struct G : F {
  G(int k) : A(3), F(k) { log(120); }
};

template <class... T> int expect(T... want) {
  const int w[] = {want...};
  if (int(sizeof...(want)) != n) return 1;
  for (int i = 0; i < n; ++i)
    if (trace[i] != w[i]) return 1;
  n = 0;
  return 0;
}

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  int r = 0;
  try {
    D d(4, 0);
    r |= 1;
  } catch (...) {
    if (checks.fail_if("thrown-4", bool(thrown != 4 || expect(11, 30, 40, 21)))) r |= 2;
  }
  try {
    D d(0, 5);
    r |= 4;
  } catch (...) {
    if (checks.fail_if("thrown-5", bool(thrown != 5 || expect(11, 30, 50, 60, 40, 21)))) r |= 8;
  }
  try {
    G g(6);
    r |= 16;
  } catch (...) {
    if (checks.fail_if("thrown-6", bool(thrown != 6 || expect(13, 100, 110, 23)))) r |= 32;
  }
  try {
    F f(7);
    r |= 64;
  } catch (...) {
    if (checks.fail_if("thrown-7", bool(thrown != 7 || expect(11, 100, 110, 21)))) r |= 128;
  }
  {
    G g(0);
    if (checks.fail_if("expect-13", bool(expect(13, 100, 120)))) r |= 256;
  }
  if (checks.fail_if("expect-110", bool(expect(110, 23)))) r |= 512;
  return r;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
