// XFAIL: clang Clang 23 has neither __builtin_parityg, __builtin_ffsg nor __builtin_clrsbg (docs/compatibility.toml, gnu-generic-bit-builtins).
// GCC's type-generic `__builtin_parityg`, `__builtin_ffsg` and `__builtin_clrsbg` in native code.
__extension__ typedef __int128 i128;
__extension__ typedef unsigned __int128 u128;

volatile int one_in = 1;
volatile int zero_in = 0;

int main() {
  const int one = one_in, zero = zero_in;
  if (__builtin_parityg((unsigned)one) != 1 || __builtin_parityg((unsigned char)(one * 3)) != 0) return 1;
  if (__builtin_parityg((u128)one << 127) != 1 || __builtin_parityg(((u128)one << 64) | 1) != 0) return 2;

  if (__builtin_ffsg(zero) != 0 || __builtin_ffsg(one << 9) != 10 || __builtin_ffsg(-one) != 1) return 3;
  if (__builtin_ffsg((signed char)(-128 * one)) != 8 || __builtin_ffsg((short)zero) != 0) return 4;
  if (__builtin_ffsg((long long)one << 50) != 51 || __builtin_ffsg((i128)one << 100) != 101) return 5;
  if (__builtin_ffsg((i128)zero) != 0) return 6;

  if (__builtin_clrsbg(zero) != 31 || __builtin_clrsbg(-one) != 31 || __builtin_clrsbg(one) != 30) return 7;
  if (__builtin_clrsbg((signed char)one) != 6 || __builtin_clrsbg((short)(-2 * one)) != 14) return 8;
  if (__builtin_clrsbg((long long)-one) != 63 || __builtin_clrsbg((long long)one << 40) != 22) return 9;
  if (__builtin_clrsbg((i128)-one) != 127 || __builtin_clrsbg((i128)one << 64) != 62) return 10;
  if (__builtin_clrsbg(-((i128)one << 64)) != 63) return 11;

  int value = 12;
  if (__builtin_ffsg(value++) != 3 || value != 13) return 12;
  return 0;
}
