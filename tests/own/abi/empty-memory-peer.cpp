// The other side of empty-memory.run.cpp, compiled by Clang.
struct E {};
struct Big { E e[17]; };
struct Huge { E e[65]; };
struct Wide : E { Big b; };

long peer_take(long a, long b, long c, long d, long e, long f, Big, long g) {
  return a + b * 10 + c * 100 + d * 1000 + e * 10000 + f * 100000 + g * 1000000;
}
long peer_mix(int a, Big, int b, Huge, int c, Wide, int d) { return a * 1000 + b * 100 + c * 10 + d; }
extern long peer_seen;
Big peer_make(long x) {
  peer_seen = x;
  return {};
}
Huge peer_make_huge(long x) {
  peer_seen = x * 2;
  return {};
}

long main_take(long a, long b, long c, long d, long e, long f, Big, long g);
long main_mix(int a, Big, int b, Huge, int c, Wide, int d);
extern long main_seen;
Big main_make(long x);
Huge main_make_huge(long x);

// The calls in the other direction: this object calls the main object's definitions.
int peer_calls_main() {
  if (main_take(1, 2, 3, 4, 5, 6, Big{}, 7) != 7654321) return 1;
  if (main_mix(1, Big{}, 2, Huge{}, 3, Wide{}, 4) != 1234) return 2;
  (void)main_make(42);
  if (main_seen != 42) return 3;
  (void)main_make_huge(43);
  if (main_seen != 86) return 4;
  return 0;
}
