// Compiled by Clang: the peer of bit-field-records.run.cpp.
struct B4 { float f; int a : 3; };
struct B5 { double d; int a : 7; float g; };
struct B6 { int a : 1; double d; };
struct B7 { unsigned a : 20; unsigned b : 20; unsigned c : 30; };
struct BA { float f; float g; unsigned h : 4; };
#if defined(__x86_64__)  // PARITY: #2026, AArch64 aligned classes by value
struct alignas(16) A2 { long a; };
struct alignas(16) A6 { long a, b; };
#endif

B4 main_b4(B4 x, int k);
long main_many(B7 a, B7 b, B7 c, B7 d, B7 e, B7 f, B7 g, double h, B7 i);

B4 peer_b4(B4 x) { return {x.f * 2, x.a - 1}; }
B5 peer_b5(int k, B5 x) { return {x.d + k, x.a + k, x.g * k}; }
B6 peer_b6(B6 x, double y) { return {x.a ? 0 : -1, x.d + y}; }
B7 peer_b7(B7 x) { return {x.a + 1u, x.b + 2u, x.c + 3u}; }
BA peer_ba(BA x) { return {x.g, x.f, x.h + 1u}; }
long peer_many(B7 a, B7 b, B7 c, B7 d, B7 e, B7 f, B7 g, double h, B7 i) {
  return a.a + b.b + c.c + d.a + e.b + f.c + g.a + long(h) + i.c;
}
#if defined(__x86_64__)  // PARITY: #2026, AArch64 aligned classes by value
A2 peer_a2(A2 x) { return {x.a * 3}; }
A6 peer_a6(int i, A6 x, int j, A6 y, int k, A6 z) { return {x.a + y.a + z.a + i, x.b + y.b + z.b + j + k}; }
#endif

// Clang calls back into ycxx's functions.
int peer_calls_back() {
  const B4 b = main_b4({1.5f, 2}, 3);
  if (b.f != 4.5f || b.a != -1) return 1;
  if (main_many({1, 2, 3}, {1, 2, 3}, {1, 2, 3}, {1, 2, 3}, {1, 2, 3}, {1, 2, 3}, {1, 2, 3}, 4, {1, 2, 3}) != 20)
    return 2;
  return 0;
}
