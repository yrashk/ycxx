// [lex.fcon]/3: a binary128 long double literal beyond the largest finite value is out of range
// (#1997); ycxx, GCC and Clang make it an infinity and warn.
// FLAGS: --target=aarch64-unknown-linux-gnu
// XFAIL: gcc GCC selects its target without --target
struct Words {
  unsigned long long lo, hi;
};
constexpr bool infinite(long double x) {
  const Words w = __builtin_bit_cast(Words, x);
  return w.hi == 0x7fff000000000000 && w.lo == 0;
}
// Halfway between the largest finite value and 2^16384, then above it.
static_assert(infinite(1.1897314953572317650857593266280071e+4932L)); //! warning
static_assert(infinite(0x1.ffffffffffffffffffffffffffff8p16383L)); //! warning
static_assert(infinite(1e5000L)); //! warning
static_assert(infinite(0x1p16384L)); //! warning
static_assert(!infinite(1.18973149535723176508575932662800707e+4932L));
