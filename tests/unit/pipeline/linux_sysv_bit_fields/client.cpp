#include "shapes.hpp"

// Each shape's checks fail with its own exit status, 1 + 4 * its index + the failed check.
int main() {
  int index = 0;
#define CHECK(T)                                                                                     \
  {                                                                                                  \
    const T a = make_##T(5);                                                                         \
    if (get(a) != get(put<T>(5))) return 1 + 4 * index;                                              \
    if (take_##T(put<T>(6)) != get(put<T>(6))) return 2 + 4 * index;                                 \
    const T b = put<T>(7), c = put<T>(9);                                                            \
    if (get(echo_##T(1, a, 0.5, b, 3, c)) !=                                                         \
        get(put<T>(int((1 + get(a) * 2 + 2 + get(b) * 8 + 48 + get(c) * 32) % 1000))))               \
      return 3 + 4 * index;                                                                          \
    const T d = put<T>(11), e = put<T>(12), f = put<T>(13), g = put<T>(14), h = put<T>(15);          \
    if (many_##T(a, b, c, d, e, f, g, 3, 1.5, h) != get(a) + 2 * get(b) + 3 * get(c) + 4 * get(d) +  \
                                                        5 * get(e) + 6 * get(f) + 7 * get(g) + 24 + 13 + \
                                                        10 * get(h))                                 \
      return 4 + 4 * index;                                                                          \
    ++index;                                                                                         \
  }
  SHAPES(CHECK)
  return 0;
}
