#include "transport.hpp"

long scan(int n, ...) {
  __builtin_va_list ap;
  __builtin_va_start(ap, n);
  long found = -1;
  for (int i = 0; i < 3; ++i)
    if (__builtin_va_arg(ap, long) == first) {
      found = 10 * i + (__builtin_va_arg(ap, long) == second);
      break;
    }
  __builtin_va_end(ap);
  return found;
}

long fixed(long a, E, long b, W last, ...) {
  __builtin_va_list ap;
  __builtin_va_start(ap, last);
  long c = __builtin_va_arg(ap, long);
  __builtin_va_end(ap);
  return a * 100 + b * 10 + c;
}

long stack(long a, long b, long c, long d, long e, long f, E, long g, D3 last, ...) {
  __builtin_va_list ap;
  __builtin_va_start(ap, last);
  long h = __builtin_va_arg(ap, long);
  __builtin_va_end(ap);
  return a + b + c + d + e + f + g * 10 + h;
}

long plain(long a, E, long b, W, long c) { return a * 100 + b * 10 + c; }

E make(long, ...) { return {}; }
