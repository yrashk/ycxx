// STDOUT-CHECKS: extended-one-bits extended-negative-bits round-trip
// #1911, [bit.cast]: native code reads and writes the 10 bytes of an x87 long double's
// encoding. Its 6 padding bytes may hold anything, so the test never reads them.
// REQUIRES: linux-x86_64
// PARITY: by design: x86-64 Linux's long double is x87 extended (#645); AArch64 Linux's is binary128 (binary128-*); Apple arm64's is binary64, which bit-cast-float covers.
// STDOUT: 8000000000000000 3fff
// STDOUT: a000000000000000 c000
// STDOUT: 1 1 1
// EXIT: 0
#include <stdio.h>

struct Raw { unsigned long long lo; unsigned short hi; unsigned char pad[6]; };
struct Bytes { unsigned char b[16]; };

Raw raw(long double x) { return __builtin_bit_cast(Raw, x); }
long double cooked(Raw r) { return __builtin_bit_cast(long double, r); }
long double from_bytes(const Bytes& b) { return __builtin_bit_cast(long double, b); }
Bytes bytes(long double x) { return __builtin_bit_cast(Bytes, x); }

int main(int argc, char**) {
  const long double one = argc, minus = -2.5L * argc;
  const Raw a = raw(one), b = raw(minus);
  printf("%llx %x\n", a.lo, a.hi);
  printf("%llx %x\n", b.lo, b.hi);
  Bytes three{};
  three.b[7] = 0xc0;
  three.b[8] = 0x00;
  three.b[9] = 0x40;
  const Bytes back = bytes(0.1L * argc);
  int same = 1;
  for (int i = 0; i < 10; ++i) same &= back.b[i] == bytes(0.1L).b[i];
  printf("%d %d %d\n", cooked(b) == minus, from_bytes(three) == 3.0L * argc, same);
  return 0;
}
