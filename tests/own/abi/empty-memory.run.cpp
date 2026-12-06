// #641: a class of empty classes larger than two eightbytes is MEMORY on x86-64 System V, by the
// psABI's post-merger rule (§3.2.3: its first eightbyte is not SSE), as Clang has it: it passes
// as a stack copy and returns through the hidden result pointer. Across objects of this compiler
// and Clang, both ways; up to two eightbytes such a class takes no slot (empty-members.run.cpp).
// XFAIL: gcc@linux-x86_64 GCC 16 keeps it NO_CLASS at any size; -fcompat=gcc follows it (#641, docs/compatibility.toml, empty-class-argument-transport)
// PEER: empty-memory-peer.cpp
// EXIT: 0
struct E {};
struct Big { E e[17]; };
struct Huge { E e[65]; };
struct Wide : E { Big b; };

long peer_take(long a, long b, long c, long d, long e, long f, Big, long g);
long peer_mix(int a, Big, int b, Huge, int c, Wide, int d);
long peer_seen;
Big peer_make(long x);
Huge peer_make_huge(long x);
int peer_calls_main();

long main_take(long a, long b, long c, long d, long e, long f, Big, long g) {
  return a + b * 10 + c * 100 + d * 1000 + e * 10000 + f * 100000 + g * 1000000;
}
long main_mix(int a, Big, int b, Huge, int c, Wide, int d) { return a * 1000 + b * 100 + c * 10 + d; }
long main_seen;
Big main_make(long x) {
  main_seen = x;
  return {};
}
Huge main_make_huge(long x) {
  main_seen = x * 2;
  return {};
}

int main() {
  if (peer_take(1, 2, 3, 4, 5, 6, Big{}, 7) != 7654321) return 1;
  if (peer_mix(1, Big{}, 2, Huge{}, 3, Wide{}, 4) != 1234) return 2;
  (void)peer_make(42);
  if (peer_seen != 42) return 3;
  (void)peer_make_huge(43);
  if (peer_seen != 86) return 4;
  if (int r = peer_calls_main()) return 10 + r;
  return 0;
}
