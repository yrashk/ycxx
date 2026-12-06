#include "transport.hpp"

long take(long a, long b, long c, long d, long e, long f, Big, long g, Huge, long h) noexcept {
  return a + b * 10 + c * 100 + d * 1000 + e * 10000 + f * 100000 + g * 1000000 + h * 10000000;
}

Big make(long x) noexcept {
  seen = x;
  return {};
}
