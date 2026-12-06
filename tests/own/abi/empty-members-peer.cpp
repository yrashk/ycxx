// The other side of empty-members.run.cpp, compiled by Clang.
struct E {};
struct A : E {};
struct B : E {};
struct D3 : A, B {};
struct W : E { E e; };
struct R1 { E e[2]; };
struct R3 { W w; };
union U { E e; };

int peer_n(int a, D3, int b, W, int c, R1, int d, R3, int e, U, int f) {
  return a * 100000 + b * 10000 + c * 1000 + d * 100 + e * 10 + f;
}
D3 peer_make_d3(int) { return {}; }
W peer_make_w(int) { return {}; }
R1 peer_make_r1(int) { return {}; }
long peer_stack(long a, long b, long c, long d, long e, long f, D3, long g, W, long h, R1) {
  return a + b * 10 + c * 100 + d * 1000 + e * 10000 + f * 100000 + g * 1000000 + h * 10000000;
}

int main_n(int a, D3, int b, W, int c, R1, int d, R3, int e, U, int f);
W main_make_w(int);
long main_stack(long a, long b, long c, long d, long e, long f, D3, long g, W, long h, R1);

// The calls in the other direction: this object calls the main object's definitions.
int peer_calls_main() {
  if (main_n(1, D3{}, 2, W{}, 3, R1{}, 4, R3{}, 5, U{}, 6) != 123456) return 1;
  (void)main_make_w(0);
  if (main_stack(1, 2, 3, 4, 5, 6, D3{}, 7, W{}, 8, R1{}) != 87654321) return 2;
  return 0;
}
