#include "shapes.hpp"

#define DEFINE(T)                                                                                    \
  T make_##T(int n) noexcept { return put<T>(n); }                                                   \
  long take_##T(T a) noexcept { return get(a); }                                                     \
  T echo_##T(int i, T a, double d, T b, long e, T c) noexcept {                                      \
    return put<T>(int((i + get(a) * 2 + long(d * 4) + get(b) * 8 + e * 16 + get(c) * 32) % 1000));    \
  }                                                                                                  \
  long many_##T(T a, T b, T c, T d, T e, T f, T g, int i, double dd, T h) noexcept {                 \
    return get(a) + 2 * get(b) + 3 * get(c) + 4 * get(d) + 5 * get(e) + 6 * get(f) + 7 * get(g) +    \
           8 * i + long(9 * dd) + 10 * get(h);                                                       \
  }
SHAPES(DEFINE)
