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

int main() {
  const unsigned char b = byte_in;
  const unsigned short h = half_in;
  const unsigned w = word_in;
  const unsigned long long d = wide_in;
  const u128 q = (u128)d << 64 | 0x30;
  const u128 high = (u128)d << 64;

  if (__builtin_ctzg(b) != 3 || __builtin_clzg(b) != 2) return 1;
  if (__builtin_ctzg(h) != 8 || __builtin_clzg(h) != 7) return 2;
  if (__builtin_ctzg(w) != 31 || __builtin_clzg(w) != 0) return 3;
  if (__builtin_ctzg(d) != 40 || __builtin_clzg(d) != 23) return 4;
  if (__builtin_ctzg(q) != 4 || __builtin_clzg(q) != 23) return 5;
  if (__builtin_ctzg(high) != 104 || __builtin_clzg((u128)0x30) != 122) return 6;

  // The fallback for zero, and the count for nonzero operands.
  const unsigned z = zero_in;
  if (__builtin_ctzg(z, fallback_in) != -3 || __builtin_clzg(z, 32) != 32) return 7;
  if (__builtin_ctzg((unsigned char)z, 8) != 8 || __builtin_clzg((unsigned short)z, 16) != 16) return 8;
  if (__builtin_ctzg((u128)z, 128) != 128 || __builtin_clzg((u128)z, -1) != -1) return 9;
  if (__builtin_ctzg(b, 8) != 3 || __builtin_clzg(q, 128) != 23 || __builtin_ctzg(high, 0) != 104) return 10;
  if (__builtin_clzg((unsigned long long)z, 64) != 64 || __builtin_ctzg(d, 64) != 40) return 11;

  if (__builtin_popcountg(b) != 2 || __builtin_popcountg(z) != 0) return 12;
  if (__builtin_popcountg((unsigned)~z) != 32 || __builtin_popcountg(~(unsigned long long)z) != 64) return 13;
  if (__builtin_popcountg(q) != 3 || __builtin_popcountg(~(u128)z) != 128) return 14;

  // Single evaluation of the operand and the fallback.
  unsigned value = 12;
  int other = 5;
  if (__builtin_ctzg(value++, other++) != 2 || value != 13 || other != 6) return 15;
  unsigned none = 0;
  if (__builtin_clzg(none++, other++) != 6 || none != 1 || other != 7) return 16;
  if (__builtin_popcountg(value++) != 3 || value != 14) return 17;
  return 0;
}
