// The GCC side of mixed.cpp's calls (DECISIONS §5.4).
#include "mixed.h"

long peer_stacked(long a, long b, long c, long d, long e, long f, long g, long h, char i, short j, int k, long l) {
  return a + b + c + d + e + f + g + h + i + j + k + l;
}
double peer_floating(double a, float b, double c, float d, double e, float f, double g, float h, double i, float j) {
  return a + b + c + d + e + f + g + h + i + j;
}
__int128 peer_wide(int a, __int128 b) { return b + a; }
long peer_pair(Pair p) { return p.a - p.b; }
Pair peer_make_pair(long a, long b) { return {a, b}; }
long peer_big(Big b) { return b.a + b.b + b.c; }
Big peer_make_big(long x) { return {x, x + 1, x + 2}; }
float peer_floats(Floats f) { return f.x + f.y + f.z; }
int peer_empty(Empty, int x) { return x; }
extern "C" int peer_sum(int n, ...) {
  __builtin_va_list ap;
  __builtin_va_start(ap, n);
  int sum = 0;
  for (int i = 0; i < n; ++i) sum += i % 2 ? static_cast<int>(__builtin_va_arg(ap, double)) : __builtin_va_arg(ap, int);
  __builtin_va_end(ap);
  return sum;
}
extern "C" long peer_vsum(int n, __builtin_va_list ap) {
  long total = 0;
  for (int i = 0; i < n; ++i) total += __builtin_va_arg(ap, long);
  return total;
}
float peer_stacked_hfa(double, double, double, double, double, double, double, double, F3 s, F2 t) {
  return s.x + 10 * s.y + 100 * s.z + 1000 * t.x + 10000 * t.y;
}
extern "C" unsigned long peer_long_double_high(__builtin_va_list ap) {
  long double v = __builtin_va_arg(ap, long double);
  unsigned long words[2];
  __builtin_memcpy(words, &v, sizeof words);
  return words[1];
}
int peer_global = 7;
const char peer_text[] = "peer";
long peer_table[4] = {10, 20, 30, 40};

long peer_calls_back() {
  if (ycxx_stacked(1, 2, 3, 4, 5, 6, 7, 8, 9, -10, 11, 12) != 58) return 1;
  if (ycxx_wide(-1, (__int128{3} << 64) + 1) != (__int128{3} << 64)) return 2;
  if (ycxx_pair({50, 8}) != 42) return 3;
  Big b = ycxx_make_big(10);
  if (b.a != 10 || b.b != 11 || b.c != 12) return 4;
  if (ycxx_floats({0.5f, 1.5f, 2.0f}) != 4.0f) return 5;
  if (ycxx_empty({}, 9) != 9) return 7;
  if (ycxx_sum(4, 1L, 2.5, 3L, 4.5) != 11.0) return 9;
  if (ycxx_sum(12, 1L, 1.0, 1L, 1.0, 1L, 1.0, 1L, 1.0, 1L, 1.0, 1L, 1.0) != 12.0) return 10;
  if (ycxx_stacked_hfa(0, 0, 0, 0, 0, 0, 0, 0, F3{1, 2, 3}, F2{4, 5}) != 54321.0f) return 11;
  // 2.5 in binary128: the high word holds the sign, exponent and the significand's top bits.
  if (ycxx_forward_long_double(1, 2.5L) != 0x4000400000000000ul) return 12;
  if (ycxx_global != 5) return 8;
  ycxx_global = 6;
  return 0;
}
