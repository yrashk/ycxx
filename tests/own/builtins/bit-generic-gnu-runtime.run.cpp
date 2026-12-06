// CHECKS: parityg-1 parityg-1-2 ffsg-0 ffsg-8 ffsg-51 ffsg-0-2 clrsbg-31 clrsbg-6 clrsbg-63
// CHECKS: clrsbg-127 clrsbg-63-2 ffsg-3
#include "../coverage-checks.h"
// XFAIL: clang Clang 23 has neither __builtin_parityg, __builtin_ffsg nor __builtin_clrsbg (docs/compatibility.toml, gnu-generic-bit-builtins).
// GCC's type-generic `__builtin_parityg`, `__builtin_ffsg` and `__builtin_clrsbg` in native code.
__extension__ typedef __int128 i128;
__extension__ typedef unsigned __int128 u128;

volatile int one_in = 1;
volatile int zero_in = 0;

using Coverage = ycxx_test::Checks<12>;

static int exercise(Coverage& checks) {
  const int one = one_in, zero = zero_in;
  checks.fail_if("parityg-1", (__builtin_parityg((unsigned)one) != 1 || __builtin_parityg((unsigned char)(one * 3)) != 0) ? true : false);
  checks.fail_if("parityg-1-2", (__builtin_parityg((u128)one << 127) != 1 || __builtin_parityg(((u128)one << 64) | 1) != 0) ? true : false);

  checks.fail_if("ffsg-0", (__builtin_ffsg(zero) != 0 || __builtin_ffsg(one << 9) != 10 || __builtin_ffsg(-one) != 1) ? true : false);
  checks.fail_if("ffsg-8", (__builtin_ffsg((signed char)(-128 * one)) != 8 || __builtin_ffsg((short)zero) != 0) ? true : false);
  checks.fail_if("ffsg-51", (__builtin_ffsg((long long)one << 50) != 51 || __builtin_ffsg((i128)one << 100) != 101) ? true : false);
  checks.fail_if("ffsg-0-2", (__builtin_ffsg((i128)zero) != 0) ? true : false);

  checks.fail_if("clrsbg-31", (__builtin_clrsbg(zero) != 31 || __builtin_clrsbg(-one) != 31 || __builtin_clrsbg(one) != 30) ? true : false);
  checks.fail_if("clrsbg-6", (__builtin_clrsbg((signed char)one) != 6 || __builtin_clrsbg((short)(-2 * one)) != 14) ? true : false);
  checks.fail_if("clrsbg-63", (__builtin_clrsbg((long long)-one) != 63 || __builtin_clrsbg((long long)one << 40) != 22) ? true : false);
  checks.fail_if("clrsbg-127", (__builtin_clrsbg((i128)-one) != 127 || __builtin_clrsbg((i128)one << 64) != 62) ? true : false);
  checks.fail_if("clrsbg-63-2", (__builtin_clrsbg(-((i128)one << 64)) != 63) ? true : false);

  int value = 12;
  checks.fail_if("ffsg-3", (__builtin_ffsg(value++) != 3 || value != 13) ? true : false);
  return 0;
}

int main() {
  Coverage checks;
  const int status = exercise(checks);
  checks.report();
  return status ? status : (checks.passed() ? 0 : 1);
}
