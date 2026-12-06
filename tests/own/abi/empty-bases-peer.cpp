// The other side of empty-bases.run.cpp, compiled by Clang.
struct E {};
struct F {};
struct D1 : E {};
struct D2 : E, F {};
struct D4 : D1 {};
struct X1 : E { int a; };
struct X2 : E, F { double d; long n; };
struct X3 : E { long a, b, c; };

int peer_d(int a, D1, int b, D2, int c, D4, int d) { return a * 1000 + b * 100 + c * 10 + d; }
D1 peer_make_d1(int) { return {}; }
D2 peer_make_d2(int) { return {}; }
D4 peer_make_d4(int) { return {}; }
int peer_x(X1 x1, X2 x2, X3 x3, int b) {
  return x1.a + int(x2.d * 2) * 10 + int(x2.n) * 100 + int(x3.a + x3.b + x3.c) * 1000 + b * 10000;
}
X1 peer_make_x1(int v) {
  X1 x;
  x.a = v;
  return x;
}
X2 peer_make_x2(int v) {
  X2 x;
  x.d = v + 0.5;
  x.n = v * 2;
  return x;
}
X3 peer_make_x3(int v) {
  X3 x;
  x.a = v, x.b = v + 1, x.c = v + 2;
  return x;
}
long peer_many(D1, long a, D2, long b, D4, long c, long d, long e, long f, D1, long g, long h) {
  return a + b * 10 + c * 100 + d * 1000 + e * 10000 + f * 100000 + g * 1000000 + h * 10000000;
}

int main_d(int a, D1, int b, D2, int c, D4, int d);
D2 main_make_d2(int);
int main_x(X1 x1, X2 x2, X3 x3, int b);
X2 main_make_x2(int);
long main_many(D1, long a, D2, long b, D4, long c, long d, long e, long f, D1, long g, long h);

// The calls in the other direction: this object calls the main object's definitions.
int peer_calls_main() {
  if (main_d(1, D1{}, 2, D2{}, 3, D4{}, 4) != 1234) return 1;
  (void)main_make_d2(0);
  X1 x1;
  x1.a = 1;
  X2 x2;
  x2.d = 1;
  x2.n = 3;
  X3 x3;
  x3.a = 1, x3.b = 2, x3.c = 4;
  if (main_x(x1, x2, x3, 5) != 57321) return 2;
  X2 r2 = main_make_x2(3);
  if (r2.d != 3.5 || r2.n != 6) return 3;
  if (main_many(D1{}, 1, D2{}, 2, D4{}, 3, 4, 5, 6, D1{}, 7, 8) != 87654321) return 4;
  return 0;
}
