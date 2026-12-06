// CHECKS: expect-11 d-a expect-81 expect-30 expect-60 expect-15 e-b a-a expect-95
#include "../coverage-checks.h"
// #1780 Itanium C++ ABI §2.6: a diamond's VTT and construction tables interoperate with Clang's.
// `D`'s complete-object constructor and destructor here pass the sub-VTTs of `D`'s VTT to the
// peer's base-object entries of `B`; the peer's `E` passes its own VTT's sub-VTT to `D`'s
// base-object entries here, which pass it on to `B`'s and `C`'s. Each reads the virtual base
// through the table it installed.
// PEER: diamond-vtt-peer.cpp
// EXIT: 0
#include "diamond-vtt-peer.h"
int trace[32];
int n;
void log(int v) { trace[n++] = v; }
C::C() : A(3), c(a * 10) { log(50); }
C::~C() { log(60); }
D::D() : d(b + c) { log(70); }
D::~D() { log(80 + a); }

template <class... T> int expect(T... want) {
  const int w[] = {want...};
  if (int(sizeof...(want)) != n) return 1;
  for (int i = 0; i < n; ++i)
    if (trace[i] != w[i]) return 1;
  n = 0;
  return 0;
}

using Coverage = ycxx_test::Checks<9>;

static int exercise(Coverage& checks) {
  int r = 0;
  {
    D d;
    if (checks.fail_if("expect-11", bool(expect(11, 30, 50, 70)))) r |= 1;
    if (checks.fail_if("d-a", bool(d.a != 1 || d.b != 10 || d.c != 10 || d.d != 20 || peer_reads(d) != 1101))) r |= 2;
  }
  if (checks.fail_if("expect-81", bool(expect(81, 60, 40, 21)))) r |= 4;
  {
    C c;
    if (checks.fail_if("expect-30", bool(expect(13, 50) || c.c != 30))) r |= 8;
  }
  if (checks.fail_if("expect-60", bool(expect(60, 23)))) r |= 16;
  E* e = make_e();
  if (checks.fail_if("expect-15", bool(expect(15, 30, 50, 70, 90)))) r |= 32;
  if (checks.fail_if("e-b", bool(e->b != 50 || e->c != 50 || e->d != 100 || e->e != 101 || peer_reads(*e) != 5501))) r |= 64;
  D& d = *e;
  A& a = d;
  if (checks.fail_if("a-a", bool(a.a != 5))) r |= 128;
  destroy_e(e);
  if (checks.fail_if("expect-95", bool(expect(95, 85, 60, 40, 25)))) r |= 256;
  return r;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
