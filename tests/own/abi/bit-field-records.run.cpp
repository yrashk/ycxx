// CHECKS: float-bitfield double-float-bitfield split-bitfield wide-bitfields mixed-floats
// CHECKS: register-exhaustion aligned-register@x86_64 aligned-stack@x86_64 callback
#include "../coverage-checks.h"
// #1933: records with bit-fields or alignment specifiers, by value across objects of ycxx and
// Clang, both ways. On x86-64 Linux (AMD64 psABI §3.2.3) a bit-field is INTEGER over the bytes its
// bits occupy, so it turns a float's eightbyte INTEGER (`B4`, `BA`); an alignment specifier's
// padding is NO_CLASS (`A2`, one GPR), and a 16-byte aligned record past the registers takes a
// 16-byte aligned stack slot (`A6`). On AArch64 a record with a bit-field is no homogeneous
// aggregate, so it goes in general registers.
// PEER: bit-field-records-peer.cpp
// EXIT: 0
struct B4 { float f; int a : 3; };
struct B5 { double d; int a : 7; float g; };
struct B6 { int a : 1; double d; };
struct B7 { unsigned a : 20; unsigned b : 20; unsigned c : 30; };
struct BA { float f; float g; unsigned h : 4; };
#if defined(__x86_64__)  // PARITY: #2026, AArch64 aligned classes by value
struct alignas(16) A2 { long a; };
struct alignas(16) A6 { long a, b; };
A2 peer_a2(A2 x);
A6 peer_a6(int i, A6 x, int j, A6 y, int k, A6 z);
#endif

B4 peer_b4(B4 x);
B5 peer_b5(int k, B5 x);
B6 peer_b6(B6 x, double y);
B7 peer_b7(B7 x);
BA peer_ba(BA x);
long peer_many(B7 a, B7 b, B7 c, B7 d, B7 e, B7 f, B7 g, double h, B7 i);
int peer_calls_back();

B4 main_b4(B4 x, int k) {
  B4 r{};
  r.f = x.f * 3;
  r.a = x.a - k;
  return r;
}
long main_many(B7 a, B7 b, B7 c, B7 d, B7 e, B7 f, B7 g, double h, B7 i) {
  return a.a + b.b + c.c + d.a + e.b + f.c + g.a + long(h) + i.c;
}

#if defined(__x86_64__)  // PARITY: #2026, AArch64 aligned classes by value
using Coverage = ycxx_test::Checks<9>;
#else
using Coverage = ycxx_test::Checks<7>;
#endif

int main() {
  Coverage checks;
  B4 b4{};
  b4.f = 1.25f;
  b4.a = 3;
  const B4 r4 = peer_b4(b4);
  checks.check("float-bitfield", r4.f == 2.5f && r4.a == 2);
  B5 b5{};
  b5.d = 0.5;
  b5.a = 9;
  b5.g = 2;
  const B5 r5 = peer_b5(3, b5);
  checks.check("double-float-bitfield", r5.d == 3.5 && r5.a == 12 && r5.g == 6);
  B6 b6{};
  b6.a = -1;
  b6.d = 1.5;
  const B6 r6 = peer_b6(b6, 2);
  checks.check("split-bitfield", r6.a == 0 && r6.d == 3.5);
  B7 b7{};
  b7.a = 1000;
  b7.b = 2000;
  b7.c = 3000;
  const B7 r7 = peer_b7(b7);
  checks.check("wide-bitfields", r7.a == 1001 && r7.b == 2002 && r7.c == 3003);
  BA ba{};
  ba.f = 0.5f;
  ba.g = 1.5f;
  ba.h = 14;
  const BA ra = peer_ba(ba);
  checks.check("mixed-floats", ra.f == 1.5f && ra.g == 0.5f && ra.h == 15);
  checks.check("register-exhaustion", peer_many(b7, b7, b7, b7, b7, b7, b7, 4.5, b7)
                                    == 1000 + 2000 + 3000 + 1000 + 2000 + 3000 + 1000 + 4 + 3000);
#if defined(__x86_64__)  // PARITY: #2026, AArch64 aligned classes by value
  checks.check("aligned-register", peer_a2({7}).a == 21);
  const A6 r6a = peer_a6(1, {2, 3}, 4, {5, 6}, 7, {8, 9});
  checks.check("aligned-stack", r6a.a == 16 && r6a.b == 29);
#endif
  checks.check("callback", peer_calls_back() == 0);
  checks.report();
  return checks.passed() ? 0 : 1;
}
