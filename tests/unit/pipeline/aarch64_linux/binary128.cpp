// binary128 long double at run time: the soft-float routines of the runtime for arithmetic,
// comparisons and conversions, checked against ycxx's constant evaluator (which computes
// binary128 in ycxx.fp) and against GCC through calls both ways (binary128_peer.cpp).
#include "binary128.h"

long double ycxx_add(long double a, long double b) { return a + b; }
long double ycxx_stacked(long double a, long double b, long double c, long double d, long double e, long double f,
                         long double g, long double h, long double i, long double j) {
  return a + b + c + d + e + f + g + h + 10 * i + 100 * j;
}
long double ycxx_hfa(L2 v) { return v.a - v.b; }
L2 ycxx_make_hfa(long double x) { return {x, x / 4}; }
extern "C" long double ycxx_vsum(int n, ...) {
  __builtin_va_list ap;
  __builtin_va_start(ap, n);
  long double total = 0;
  for (int i = 0; i < n; ++i) total += i % 2 ? __builtin_va_arg(ap, double) : __builtin_va_arg(ap, long double);
  __builtin_va_end(ap);
  return total;
}

bool ycxx_is_third(long double v) { return v == 1.0L / 3; }
long double ycxx_third(long double v) { return v / 3; }

template <class T>
T opaque(T v) {
  volatile T copy = v;
  return copy;
}

// Equal values: exactly the same number, as none of these is a NaN or a zero.
bool same(long double a, long double b) { return a == b; }

int arithmetic() {
  const long double third = opaque(1.0L) / opaque(3.0L);
  constexpr long double constant_third = 1.0L / 3.0L;
  if (!same(third, constant_third)) return 1;
  if (!same(opaque(1.5L) * opaque(-2.25L), 1.5L * -2.25L)) return 2;
  if (!same(opaque(1e300L) + opaque(1e-300L), 1e300L + 1e-300L)) return 3;
  if (!same(opaque(0.1L) - opaque(0.3L), 0.1L - 0.3L)) return 4;
  if (!same(-opaque(2.0L), -2.0L)) return 5;
  if (!same(__builtin_fabsl(opaque(-7.5L)), 7.5L)) return 6;
  return 0;
}

int comparisons() {
  const long double one = opaque(1.0L), two = opaque(2.0L), nan = opaque(__builtin_nanl(""));
  if (!(one < two) || !(one <= two) || one > two || one >= two || one == two || !(one != two)) return 1;
  if (nan < one || nan <= one || nan > one || nan >= one || nan == nan || !(nan != nan)) return 2;
  if (!opaque(0.5L) || opaque(0.0L)) return 3;
  long double chosen = one < two ? opaque(4.0L) : opaque(5.0L);
  if (chosen != 4) return 4;
  return 0;
}

int conversions() {
  if (!same(opaque(1.1f), static_cast<long double>(1.1f))) return 1;
  if (!same(opaque(0.1), static_cast<long double>(0.1))) return 2;
  if (static_cast<double>(opaque(1.0L) / 3) != 1.0 / 3) return 3;
  if (static_cast<float>(opaque(2.5L)) != 2.5f) return 4;
  if (static_cast<int>(opaque(-7.9L)) != -7 || static_cast<unsigned>(opaque(4e9L)) != 4000000000u) return 5;
  if (static_cast<long>(opaque(-1e18L)) != -1000000000000000000L) return 6;
  if (static_cast<unsigned long>(opaque(1.8e19L)) != 18000000000000000000UL) return 7;
  if (static_cast<__int128>(opaque(1e30L)) != static_cast<__int128>(1e30L)) return 8;
  if (static_cast<unsigned __int128>(opaque(3e38L)) != static_cast<unsigned __int128>(3e38L)) return 9;
  if (!same(static_cast<long double>(opaque(-12345)), -12345.0L)) return 10;
  if (!same(static_cast<long double>(opaque(4000000000u)), 4000000000.0L)) return 11;
  if (!same(static_cast<long double>(opaque(-123456789012345L)), -123456789012345.0L)) return 12;
  if (!same(static_cast<long double>(opaque(18000000000000000000UL)), 18000000000000000000.0L)) return 13;
  const __int128 big = static_cast<__int128>(1) << 100;
  if (!same(static_cast<long double>(opaque(big)), static_cast<long double>(big))) return 14;
  if (!same(static_cast<long double>(opaque(static_cast<unsigned __int128>(big) * 3)),
            static_cast<long double>(static_cast<unsigned __int128>(big) * 3)))
    return 15;
  return 0;
}

long double stored = 2.5L;
L2 pair_of = {1.5L, 2.5L};

int main() {
  if (int failed = arithmetic()) return 10 + failed;
  if (int failed = comparisons()) return 20 + failed;
  if (int failed = conversions()) return 30 + failed;
  stored = stored * 2;
  if (stored != 5 || pair_of.b - pair_of.a != 1) return 50;
  if (peer_add(1.25L, 2.5L) != 3.75L) return 60;
  if (peer_mix(2, 1.5L, 4.0, 0.25L) != 7.75L) return 61;
  if (peer_stacked(1, 1, 1, 1, 1, 1, 1, 1, 2, 3) != 328) return 62;
  if (peer_hfa({7.5L, 0.5L}) != 7.0L) return 63;
  L2 h = peer_make_hfa(3);
  if (h.a != 3 || h.b != 0.75L) return 64;
  if (peer_vsum(4, 1.5L, 2.0, 3.25L, 4.0) != 10.75L) return 65;
  if (peer_vsum(12, 1.0L, 1.0, 1.0L, 1.0, 1.0L, 1.0, 1.0L, 1.0, 1.0L, 1.0, 1.0L, 1.0) != 12) return 66;
  if (!peer_is_third(opaque(1.0L) / 3) || peer_third(opaque(1.0L)) != 1.0L / 3) return 67;
  L2 thirds = peer_thirds(1);
  if (thirds.a != 1.0L / 3 || thirds.b != 2.0L / 3) return 68;
  if (int failed = peer_calls_back()) return 70 + failed;
  return 0;
}
