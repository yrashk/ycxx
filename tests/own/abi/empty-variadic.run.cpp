// CHECKS: peer-pointer peer-variadic-fixed peer-variadic-stack peer-ellipsis peer-result peer-calls-main
#include "../coverage-checks.h"
// #641, [expr.call]/12: call-trivial empty classes through function pointers and C variadic
// functions, as fixed parameters and results and as arguments an ellipsis matches. On x86-64
// Linux a NO_CLASS class of up to 16 bytes takes no register or stack slot in any of these
// (AMD64 psABI §3.2.3), as GCC and Clang agree; AAPCS64 on Linux gives it a slot of its own.
// Across objects of this compiler and Clang: each scan of an ellipsis reports the slots it
// skipped, which must match the peer's own call with the same class. Apple arm64 has its own
// rules for empty classes and ellipses, so there the test checks only that agreement.
// XFAIL: gcc@darwin-arm64 GCC on Darwin passes empty classes, which Clang ignores; on x86-64 Linux they agree
// XFAIL: ycxx@darwin-arm64 a class argument through an ellipsis on Apple arm64 (#196)
// PEER: empty-variadic-peer.cpp
// EXIT: 0
typedef __builtin_va_list va_list;
struct E {};
struct A : E {};
struct B : E {};
struct D3 : A, B {};  // two E subobjects, two bytes
struct W : E { E e; };  // an empty member: no empty class, and no data

constexpr long first = 0x5eed5eed5eedL, second = 0x0dd5eed0dd5L;

// 10 * the slots before `first`, plus 1 when `second` follows it; -1 if neither of the three
// slots read holds `first`.
long main_scan(int, ...);
long main_plain(long a, E, long b, D3, long c);
long main_fixed(long a, E, long b, D3, ...);
long main_stack(long a, long b, long c, long d, long e, long f, E, long g, D3, ...);
E main_make(long, ...);
long peer_scan(int, ...);
long peer_scan_own(int shape);  // the peer's own call of peer_scan with E, D3 or W (0, 1, 2)
long peer_plain(long a, E, long b, D3, long c);
long peer_fixed(long a, E, long b, D3, ...);
long peer_stack(long a, long b, long c, long d, long e, long f, E, long g, D3, ...);
E peer_make(long, ...);
long peer_calls_main();

long main_scan(int n, ...) {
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
long main_plain(long a, E, long b, D3, long c) { return a * 100 + b * 10 + c; }
long main_fixed(long a, E, long b, D3 last, ...) {
  va_list ap;
  __builtin_va_start(ap, last);
  long c = __builtin_va_arg(ap, long);
  __builtin_va_end(ap);
  return a * 100 + b * 10 + c;
}
long main_stack(long a, long b, long c, long d, long e, long f, E, long g, D3 last, ...) {
  va_list ap;
  __builtin_va_start(ap, last);
  long h = __builtin_va_arg(ap, long);
  __builtin_va_end(ap);
  return a + b + c + d + e + f + g * 10 + h;
}
E main_make(long, ...) { return {}; }

using Coverage = ycxx_test::Checks<6>;

static int exercise(Coverage& checks) {
  long (*volatile plain)(long, E, long, D3, long) = peer_plain;
  checks.fail_if("peer-pointer", plain(1, E{}, 2, D3{}, 3) != 123);
  long (*volatile fixed)(long, E, long, D3, ...) = peer_fixed;
  checks.fail_if("peer-variadic-fixed", peer_fixed(1, E{}, 2, D3{}, 3L) != 123 || fixed(4, E{}, 5, D3{}, 6L) != 456);
  checks.fail_if("peer-variadic-stack", peer_stack(0, 0, 0, 0, 0, 1, E{}, 2, D3{}, 3L) != 24);
  const long scans[] = {peer_scan(0, E{}, first, second), peer_scan(0, D3{}, first, second),
                        peer_scan(0, W{}, first, second)};
  bool ellipsis = true;
  for (int shape = 0; shape < 3; ++shape) {
    const long own = peer_scan_own(shape);
    ellipsis = ellipsis && own >= 1 && own % 10 == 1 && scans[shape] == own;
#if defined(__x86_64__) && defined(__linux__)
    ellipsis = ellipsis && own == 1;  // NO_CLASS takes no slot (AMD64 psABI §3.2.3)
#elif defined(__aarch64__) && defined(__linux__)
    ellipsis = ellipsis && own == 11;  // a slot of its own, as a named argument (AAPCS64)
#endif
  }
  checks.fail_if("peer-ellipsis", !ellipsis);
  E (*volatile make)(long, ...) = peer_make;
  checks.fail_if("peer-result", plain(1, peer_make(1, E{}, 2L), 2, D3{}, 3) != 123 ||
                                     peer_plain(4, make(1, D3{}), 5, D3{}, 6) != 456);
  checks.fail_if("peer-calls-main", peer_calls_main() != 0);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
