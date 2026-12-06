// CHECKS: ctzg-3 ctzg-8 ctzg-31 ctzg-40 ctzg-4 ctzg-104 ctzg-negative-3 ctzg-8-2 ctzg-128
// CHECKS: ctzg-3-2 clzg-64 popcountg-2 popcountg-32 popcountg-3 ctzg-2 clzg-6 popcountg-3-2
#include "../coverage-checks.h"
// GNU type-generic bit counts in native code, on each unsigned integer width, with and without the
// fallback. Each call evaluates its operands once.
__extension__ typedef unsigned __int128 u128;

volatile unsigned char byte_in = 0x28;
volatile unsigned short half_in = 0x0100;
volatile unsigned word_in = 0x8000'0000u;
volatile unsigned long long wide_in = 1ull << 40;
volatile unsigned zero_in = 0;
volatile int fallback_in = -3;

template <class T>
T read(volatile T& v) { return v; }

using Coverage = ycxx_test::Checks<17>;

static int exercise(Coverage& checks) {
  const unsigned char b = byte_in;
  const unsigned short h = half_in;
  const unsigned w = word_in;
  const unsigned long long d = wide_in;
  const u128 q = (u128)d << 64 | 0x30;
  const u128 high = (u128)d << 64;

  checks.fail_if("ctzg-3", (__builtin_ctzg(b) != 3 || __builtin_clzg(b) != 2) ? true : false);
  checks.fail_if("ctzg-8", (__builtin_ctzg(h) != 8 || __builtin_clzg(h) != 7) ? true : false);
  checks.fail_if("ctzg-31", (__builtin_ctzg(w) != 31 || __builtin_clzg(w) != 0) ? true : false);
  checks.fail_if("ctzg-40", (__builtin_ctzg(d) != 40 || __builtin_clzg(d) != 23) ? true : false);
  checks.fail_if("ctzg-4", (__builtin_ctzg(q) != 4 || __builtin_clzg(q) != 23) ? true : false);
  checks.fail_if("ctzg-104", (__builtin_ctzg(high) != 104 || __builtin_clzg((u128)0x30) != 122) ? true : false);

  // The fallback for zero, and the count for nonzero operands.
  const unsigned z = zero_in;
  checks.fail_if("ctzg-negative-3", (__builtin_ctzg(z, fallback_in) != -3 || __builtin_clzg(z, 32) != 32) ? true : false);
  checks.fail_if("ctzg-8-2", (__builtin_ctzg((unsigned char)z, 8) != 8 || __builtin_clzg((unsigned short)z, 16) != 16) ? true : false);
  checks.fail_if("ctzg-128", (__builtin_ctzg((u128)z, 128) != 128 || __builtin_clzg((u128)z, -1) != -1) ? true : false);
  checks.fail_if("ctzg-3-2", (__builtin_ctzg(b, 8) != 3 || __builtin_clzg(q, 128) != 23 || __builtin_ctzg(high, 0) != 104) ? true : false);
  checks.fail_if("clzg-64", (__builtin_clzg((unsigned long long)z, 64) != 64 || __builtin_ctzg(d, 64) != 40) ? true : false);

  checks.fail_if("popcountg-2", (__builtin_popcountg(b) != 2 || __builtin_popcountg(z) != 0) ? true : false);
  checks.fail_if("popcountg-32", (__builtin_popcountg((unsigned)~z) != 32 || __builtin_popcountg(~(unsigned long long)z) != 64) ? true : false);
  checks.fail_if("popcountg-3", (__builtin_popcountg(q) != 3 || __builtin_popcountg(~(u128)z) != 128) ? true : false);

  // Single evaluation of the operand and the fallback.
  unsigned value = 12;
  int other = 5;
  checks.fail_if("ctzg-2", (__builtin_ctzg(value++, other++) != 2 || value != 13 || other != 6) ? true : false);
  unsigned none = 0;
  checks.fail_if("clzg-6", (__builtin_clzg(none++, other++) != 6 || none != 1 || other != 7) ? true : false);
  checks.fail_if("popcountg-3-2", (__builtin_popcountg(value++) != 3 || value != 14) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
