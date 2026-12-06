// CHECKS: peer-d5 m-a peer-mixed di-d df-d fi-f ff-a a-d-0 n-p-x r-value
#include "../coverage-checks.h"
// [class.mem], [expr.call], [dcl.fct]: structs with floating members that are not small floating
// aggregates of one type: five doubles (passed and returned by address), {double; int;},
// {double; float;}, {float; int;}, and the aggregates {float a, b;}, {double d[3];} and a nested
// {{double x, y;}; double z;}; by value across objects, in both directions.
// PEER: abi-structs-peer.cpp
// EXIT: 0
struct D5 { double a, b, c, d, e; };
struct DI { double d; int i; };
struct DF { double d; float f; };
struct FI { float f; int i; };
struct FF { float a, b; };
struct Arr { double d[3]; };
struct P2 { double x, y; };
struct Nested { P2 p; double z; };

double peer_d5(D5 s, double k);
D5 peer_make_d5(double base);
double peer_mixed(DI a, DF b, FI c, FF d);
DI peer_make_di(double d, int i);
DF peer_make_df(double d, float f);
FI peer_make_fi(float f, int i);
FF peer_make_ff(float a, float b);
Arr peer_scale_arr(Arr a, double k);
Nested peer_shift(Nested n, double k);
int peer_calls_main();

double main_d5(D5 s, double k) { return (s.a + 2 * s.b + 3 * s.c + 4 * s.d + 5 * s.e) * k; }
D5 main_make_d5(double base) { return {base, base + 1, base + 2, base + 3, base + 4}; }
double main_mixed(DI a, DF b, FI c, FF d) {
  return a.d + a.i + 10 * (b.d + b.f) + 100 * (c.f + c.i) + 1000 * (d.a + d.b);
}
DF main_make_df(double d, float f) { return {d, f}; }
FI main_make_fi(float f, int i) { return {f, i}; }
Nested main_shift(Nested n, double k) { return {{n.p.x + k, n.p.y + k}, n.z + k}; }

using Coverage = ycxx_test::Checks<10>;

static int exercise(Coverage& checks) {
  checks.fail_if("peer-d5", (peer_d5({1, 1, 1, 1, 1}, 0.5) != 7.5) ? true : false);
  D5 m = peer_make_d5(0.5);
  checks.fail_if("m-a", (m.a != 0.5 || m.c != 1.5 || m.e != 2.5) ? true : false);
  checks.fail_if("peer-mixed", (peer_mixed({0.5, 1}, {0.25, 0.75f}, {0.5f, 2}, {1.5f, 2.5f}) != 4261.5) ? true : false);
  DI di = peer_make_di(2.5, -7);
  checks.fail_if("di-d", (di.d != 2.5 || di.i != -7) ? true : false);
  DF df = peer_make_df(-0.125, 3.5f);
  checks.fail_if("df-d", (df.d != -0.125 || df.f != 3.5f) ? true : false);
  FI fi = peer_make_fi(0.75f, 42);
  checks.fail_if("fi-f", (fi.f != 0.75f || fi.i != 42) ? true : false);
  FF ff = peer_make_ff(1.25f, -1.25f);
  checks.fail_if("ff-a", (ff.a != 1.25f || ff.b != -1.25f) ? true : false);
  Arr a = peer_scale_arr({{1, 2, 3}}, 0.5);
  checks.fail_if("a-d-0", (a.d[0] != 0.5 || a.d[1] != 1 || a.d[2] != 1.5) ? true : false);
  Nested n = peer_shift({{1, 2}, 3}, 0.5);
  checks.fail_if("n-p-x", (n.p.x != 1.5 || n.p.y != 2.5 || n.z != 3.5) ? true : false);
  int r = peer_calls_main();
  const int final_status = r == 0 ? 0 : 10 + r;
  checks.check("r-value", final_status == 0);
  return final_status;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
