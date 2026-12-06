// The other side of empty-variadic.run.cpp, compiled by Clang.
typedef __builtin_va_list va_list;
struct E {};
struct A : E {};
struct B : E {};
struct D3 : A, B {};
struct W : E { E e; };

constexpr long first = 0x5eed5eed5eedL, second = 0x0dd5eed0dd5L;

long main_scan(int, ...);
long main_plain(long a, E, long b, D3, long c);
long main_fixed(long a, E, long b, D3, ...);
long main_stack(long a, long b, long c, long d, long e, long f, E, long g, D3, ...);
E main_make(long, ...);

long peer_scan(int n, ...) {
  va_list ap;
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
long peer_scan_own(int shape) {
  return shape == 0 ? peer_scan(0, E{}, first, second)
         : shape == 1 ? peer_scan(0, D3{}, first, second) : peer_scan(0, W{}, first, second);
}
long peer_plain(long a, E, long b, D3, long c) { return a * 100 + b * 10 + c; }
long peer_fixed(long a, E, long b, D3 last, ...) {
  va_list ap;
  __builtin_va_start(ap, last);
  long c = __builtin_va_arg(ap, long);
  __builtin_va_end(ap);
  return a * 100 + b * 10 + c;
}
long peer_stack(long a, long b, long c, long d, long e, long f, E, long g, D3 last, ...) {
  va_list ap;
  __builtin_va_start(ap, last);
  long h = __builtin_va_arg(ap, long);
  __builtin_va_end(ap);
  return a + b + c + d + e + f + g * 10 + h;
}
E peer_make(long, ...) { return {}; }

// The calls in the other direction: this object calls the main object's definitions. Its scans
// must skip as many slots as the peer's own call of peer_scan with the same class does.
long peer_calls_main() {
  long (*volatile plain)(long, E, long, D3, long) = main_plain;
  if (plain(1, E{}, 2, D3{}, 3) != 123) return 1;
  long (*volatile fixed)(long, E, long, D3, ...) = main_fixed;
  if (main_fixed(1, E{}, 2, D3{}, 3L) != 123 || fixed(4, E{}, 5, D3{}, 6L) != 456) return 2;
  if (main_stack(0, 0, 0, 0, 0, 1, E{}, 2, D3{}, 3L) != 24) return 3;
  if (main_scan(0, E{}, first, second) != peer_scan_own(0) || main_scan(0, D3{}, first, second) != peer_scan_own(1) ||
      main_scan(0, W{}, first, second) != peer_scan_own(2))
    return 4;
  E (*volatile make)(long, ...) = main_make;
  if (plain(1, main_make(1, E{}, 2L), 2, D3{}, 3) != 123 || main_plain(4, make(1, D3{}), 5, D3{}, 6) != 456)
    return 5;
  return 0;
}
