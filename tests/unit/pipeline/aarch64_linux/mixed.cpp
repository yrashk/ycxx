// The ycxx side of calls exchanged with a GCC-compiled peer (peer.cpp), linked both ways: by ycxx
// with -nostdlib, and by GCC (DECISIONS §5.4).
#include "mixed.h"

long ycxx_stacked(long a, long b, long c, long d, long e, long f, long g, long h, char i, short j, int k, long l) {
  return a + b + c + d + e + f + g + h + i + j + k + l;
}
__int128 ycxx_wide(int a, __int128 b) { return b + a; }
long ycxx_pair(Pair p) { return p.a - p.b; }
Big ycxx_make_big(long x) { return {x, x + 1, x + 2}; }
float ycxx_floats(Floats f) { return f.x + f.y + f.z; }
int ycxx_empty(Empty, int x) { return x; }
extern "C" double ycxx_sum(int n, ...) {
  __builtin_va_list ap;
  __builtin_va_start(ap, n);
  double total = 0;
  for (int i = 0; i < n; ++i) total += i % 2 ? __builtin_va_arg(ap, double) : __builtin_va_arg(ap, long);
  __builtin_va_end(ap);
  return total;
}
// Passes its va_list to the peer, which reads it with GCC's code.
extern "C" long ycxx_forward(int n, ...) {
  __builtin_va_list ap;
  __builtin_va_start(ap, n);
  long total = peer_vsum(n, ap);
  __builtin_va_end(ap);
  return total;
}
float ycxx_stacked_hfa(double, double, double, double, double, double, double, double, F3 s, F2 t) {
  return s.x + 10 * s.y + 100 * s.z + 1000 * t.x + 10000 * t.y;
}
// The register save area keeps all of q0-q7 for the code that reads a forwarded va_list.
extern "C" unsigned long ycxx_forward_long_double(int n, ...) {
  __builtin_va_list ap;
  __builtin_va_start(ap, n);
  unsigned long high = peer_long_double_high(ap);
  __builtin_va_end(ap);
  return high;
}
int ycxx_global = 5;
long* table_entry = &peer_table[2];

int main() {
  if (peer_stacked(1, 2, 3, 4, 5, 6, 7, 8, 9, -10, 11, 12) != 58) return 1;
  if (peer_floating(1, 2, 3, 4, 5, 6, 7, 8, 9.5, 10.5f) != 56) return 2;
  if (peer_wide(-1, (__int128{3} << 64) + 1) != (__int128{3} << 64)) return 3;
  if (peer_pair({50, 8}) != 42) return 4;
  Pair p = peer_make_pair(4, 5);
  if (p.a != 4 || p.b != 5) return 5;
  if (peer_big({1, 2, 3}) != 6) return 6;
  Big b = peer_make_big(10);
  if (b.a != 10 || b.c != 12) return 7;
  if (peer_floats({0.5f, 1.5f, 2.0f}) != 4.0f) return 8;
  if (peer_empty({}, 9) != 9) return 10;
  if (peer_sum(4, 1, 2.0, 3, 4.0) != 10) return 11;
  if (peer_sum(10, 1, 2.0, 3, 4.0, 5, 6.0, 7, 8.0, 9, 10.0) != 55) return 12;
  if (ycxx_forward(9, 1L, 2L, 3L, 4L, 5L, 6L, 7L, 8L, 9L) != 45) return 15;
  if (peer_stacked_hfa(0, 0, 0, 0, 0, 0, 0, 0, F3{1, 2, 3}, F2{4, 5}) != 54321.0f) return 16;
  if (peer_global != 7 || peer_text[3] != 'r' || *table_entry != 30) return 13;
  peer_global = 8;
  if (peer_global != 8) return 14;
  if (long failed = peer_calls_back()) return 20 + static_cast<int>(failed);
  if (ycxx_global != 6) return 30;
  return 0;
}
