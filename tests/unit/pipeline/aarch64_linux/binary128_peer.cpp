// The GCC side of binary128.cpp.
#include "binary128.h"

long double peer_add(long double a, long double b) { return a + b; }
long double peer_mix(int i, long double a, double d, long double b) { return i + a * d - b; }
long double peer_stacked(long double a, long double b, long double c, long double d, long double e, long double f,
                         long double g, long double h, long double i, long double j) {
  return a + b + c + d + e + f + g + h + 10 * i + 100 * j;
}
long double peer_hfa(L2 v) { return v.a - v.b; }
L2 peer_make_hfa(long double x) { return {x, x / 4}; }
extern "C" long double peer_vsum(int n, ...) {
  __builtin_va_list ap;
  __builtin_va_start(ap, n);
  long double total = 0;
  for (int i = 0; i < n; ++i) total += i % 2 ? __builtin_va_arg(ap, double) : __builtin_va_arg(ap, long double);
  __builtin_va_end(ap);
  return total;
}

bool peer_is_third(long double v) { return v == 1.0L / 3; }
long double peer_third(long double v) { return v / 3; }
L2 peer_thirds(long double v) { return {v / 3, 2 * v / 3}; }

int peer_calls_back() {
  if (!ycxx_is_third(1.0L / 3) || ycxx_third(2) != 2.0L / 3) return 7;
  if (ycxx_add(1.25L, 2.5L) != 3.75L) return 1;
  if (ycxx_stacked(1, 1, 1, 1, 1, 1, 1, 1, 2, 3) != 328) return 2;
  if (ycxx_hfa({7.5L, 0.5L}) != 7.0L) return 3;
  L2 h = ycxx_make_hfa(3);
  if (h.a != 3 || h.b != 0.75L) return 4;
  if (ycxx_vsum(4, 1.5L, 2.0, 3.25L, 4.0) != 10.75L) return 5;
  if (ycxx_vsum(12, 1.0L, 1.0, 1.0L, 1.0, 1.0L, 1.0, 1.0L, 1.0, 1.0L, 1.0, 1.0L, 1.0) != 12) return 6;
  return 0;
}
