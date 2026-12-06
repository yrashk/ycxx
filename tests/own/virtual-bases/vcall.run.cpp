// CHECKS: call-x-11 call-x-205 w-x call-a0 w2-a0 call-np call-f1 yb-y
#include "../coverage-checks.h"
// #1780 Itanium C++ ABI §2.5.3, §3.2.3: virtual calls through every base of hierarchies whose
// virtual bases have nonvirtual dynamic bases of their own. Each call through a base whose
// final overrider is elsewhere goes through a thunk: `Th`, `Tv0_n<v>_`, or `Tvn<k>_n<v>_` for a
// non-primary base of a virtual base. The vcall offset positions count the virtual base's class's
// vbase offsets first, and the vcall order follows the primary base's whole list, the class's own
// functions, then each other base's whole list.
// EXIT: 0
struct X { int xv = 1; virtual int x() { return 10 + xv; } };
struct Y { int yv = 2; virtual int y() { return 20 + yv; } virtual int z() { return 30 + yv; } };
// A virtual base with a non-primary base `Y` (q1): `y` and `z` keep `Y`'s entries in `M`.
struct V : X, Y { int v = 3; virtual int vf() { return 40 + v; } };
struct M : virtual V { int m = 4; };
struct W : virtual V {
  int w = 5;
  int y() override { return 100 + w; }
  int x() override { return 200 + w; }
};

// A virtual base whose primary base has a virtual base of its own (q10): `W2`'s vcall positions
// in `V2`'s table come after `V2`'s two vbase offsets.
struct A0 { int a = 6; virtual int a0() { return 50 + a; } };
struct A1 { int a = 7; virtual int a1() { return 60 + a; } };
struct P : virtual A0 { int pv = 8; virtual int p() { return 70 + pv; } int a0() override { return 80 + pv; } };
struct V2 : P, virtual A1 { int vv = 9; virtual int v() { return 90 + vv; } int a1() override { return 110 + vv; } };
struct W2 : virtual V2 {
  int w = 10;
  int p() override { return 300 + w; }
  int v() override { return 400 + w; }
  int a0() override { return 500 + w; }
};

// A non-primary base whose own non-primary base is overridden through the virtual base (q11).
struct NP { int a = 11; virtual int np() { return a; } };
struct N2 { int a = 12; virtual int n2() { return a; } };
struct N : NP, N2 { int nv = 13; virtual int n() { return nv; } int n2() override { return 120 + nv; } };
struct K : X, N { int k = 14; };
struct W3 : virtual K {
  int w = 15;
  int np() override { return 600 + w; }
  int n() override { return 700 + w; }
  int n2() override { return 800 + w; }
};

// One signature in two unrelated bases of the virtual base shares one vcall offset (q3).
struct F1 { int f1 = 16; virtual int f() { return f1; } };
struct F2 { int f2 = 17; virtual int f() { return f2; } virtual int g() { return 900 + f2; } };
struct VF : F1, F2 { int vf = 18; };
struct WF : virtual VF { int w = 19; int f() override { return 1000 + w; } };

int call_x(X& o) { return o.x(); }
int call_y(Y& o) { return o.y(); }
int call_z(Y& o) { return o.z(); }
int call_vf(V& o) { return o.vf(); }
int call_a0(A0& o) { return o.a0(); }
int call_a1(A1& o) { return o.a1(); }
int call_p(P& o) { return o.p() * 10000 + o.a0(); }
int call_v(V2& o) { return o.v() * 10000 + o.a1(); }
int call_np(NP& o) { return o.np(); }
int call_n2(N2& o) { return o.n2(); }
int call_n(N& o) { return o.n() * 10000 + o.np(); }
int call_f1(F1& o) { return o.f(); }
int call_f2(F2& o) { return o.f() * 10000 + o.g(); }

using Coverage = ycxx_test::Checks<8>;

static int exercise(Coverage& checks) {
  int r = 0;
  M m;
  if (checks.fail_if("call-x-11", bool(call_x(m) != 11 || call_y(m) != 22 || call_z(m) != 32 || call_vf(m) != 43))) r |= 1;
  W w;
  if (checks.fail_if("call-x-205", bool(call_x(w) != 205 || call_y(w) != 105 || call_z(w) != 32 || call_vf(w) != 43))) r |= 2;
  if (checks.fail_if("w-x", bool(w.x() != 205 || w.y() != 105 || w.z() != 32 || w.vf() != 43))) r |= 4;
  W2 w2;
  if (checks.fail_if("call-a0", bool(call_a0(w2) != 510 || call_a1(w2) != 119 || call_p(w2) != 3100510 || call_v(w2) != 4100119))) r |= 8;
  if (checks.fail_if("w2-a0", bool(w2.a0() != 510 || w2.a1() != 119 || w2.p() != 310 || w2.v() != 410))) r |= 16;
  W3 w3;
  if (checks.fail_if("call-np", bool(call_np(w3) != 615 || call_n2(w3) != 815 || call_n(w3) != 7150615 || call_x(w3) != 11))) r |= 32;
  WF wf;
  if (checks.fail_if("call-f1", bool(call_f1(wf) != 1019 || call_f2(wf) != 10190917 || wf.f() != 1019 || wf.g() != 917))) r |= 64;
  V& vb = w;
  Y& yb = vb;
  if (checks.fail_if("yb-y", bool(yb.y() != 105 || vb.x() != 205))) r |= 128;
  return r;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
