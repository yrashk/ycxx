// [conv.double], [conv.fpprom], [conv.fpint]: conversions between aarch64-linux-gnu's binary128
// long double, float, double and the integer types in constant evaluation (#1997). Widening is
// exact; narrowing rounds to nearest, ties to even, to an infinity beyond the range; to an integer
// truncates. Expected values come from GCC 14 for aarch64-linux-gnu.
// FLAGS: --target=aarch64-unknown-linux-gnu
// XFAIL: gcc GCC selects its target without --target
struct Words {
  unsigned long long lo, hi;
};
constexpr bool is(long double x, unsigned long long hi, unsigned long long lo) {
  const Words w = __builtin_bit_cast(Words, x);
  return w.hi == hi && w.lo == lo;
}
constexpr unsigned long long bits(double x) { return __builtin_bit_cast(unsigned long long, x); }

// From double and float: exact, subnormals and NaN payloads included (a NaN is quieted).
static_assert(is(0.1, 0x3ffb999999999999, 0xa000000000000000) && is(0.1f, 0x3ffb99999a000000, 0));
static_assert(is(0x1p-1074, 0x3bcd000000000000, 0) && is(0x1p-149f, 0x3f6a000000000000, 0));
static_assert(is(-__builtin_inf(), 0xffff000000000000, 0) && is(-0.0, 0x8000000000000000, 0));
static_assert(is(__builtin_nan("0x5"), 0x7fff800000000000, 0x5000000000000000));
static_assert((long double)0.1 != 0.1L && (long double)0.5 == 0.5L && (long double)0x1.8p-3 == 0.1875L);

// To double and float: rounded to nearest, ties to even.
static_assert((double)0.1L == 0.1 && (float)0.1L == 0.1f && (double)(1.0L / 3) == 1.0 / 3);
static_assert((double)0x1.00000000000008p0L == 1.0);                  // a tie, to even below
static_assert((double)0x1.00000000000018p0L == 0x1.0000000000002p0);  // a tie, to even above
static_assert((double)0x1.000000000000080000000000001p0L == 0x1.0000000000001p0);
static_assert((double)0x1p-1075L == 0.0 && (double)0x1.8p-1075L == 0x1p-1074 && (double)0x1p-1076L == 0.0);
static_assert((double)0x1.fffffffffffffp1023L == 0x1.fffffffffffffp1023 && (double)0x1.fffffffffffff8p1023L == __builtin_inf());
static_assert((float)-0x1p128L == -__builtin_inff() && (float)0x1.fffffeffp127L == 0x1.fffffep127f);
static_assert(bits((double)-0.0L) == 0x8000000000000000 && bits((double)__builtin_nanl("0x123")) == 0x7ff8000000000000);
static_assert(bits((double)__builtin_nanl("0xfff0000000000000")) == 0x7ff800000000000f);  // the payload's top bits
static_assert((double)1e4000L == __builtin_inf() && (double)-1e-4000L == 0.0);

// From the integers: exact up to 113 bits, then rounded to nearest, ties to even.
static_assert((long double)-1 == -1.0L && (long double)0xffffffffffffffffULL == 0x1.fffffffffffffffep63L);
static_assert((long double)(-9223372036854775807LL - 1) == -0x1p63L && (long double)'A' == 65.0L);
static_assert((long double)~(unsigned __int128)0 == 0x1p128L);
static_assert((long double)(((unsigned __int128)1 << 113) - 1) == 0x1.ffffffffffffffffffffffffffffp112L);
static_assert((long double)(((unsigned __int128)1 << 114) - 1) == 0x1p114L);
static_assert((long double)(((unsigned __int128)1 << 114) + 2) == 0x1p114L);  // a tie, to even below
static_assert((long double)(((unsigned __int128)1 << 114) + 6) == 0x1.0000000000000000000000000002p114L);  // a tie, to even above
static_assert((long double)(-(__int128)(((unsigned __int128)1 << 127) - 1) - 1) == -0x1p127L);
static_assert((long double)(__int128)(((unsigned __int128)1 << 127) - 1) == 0x1p127L);
static_assert(is((long double)0, 0, 0) && is((long double)0u, 0, 0));

// To the integers: truncated toward zero.
static_assert((int)-2.75L == -2 && (unsigned)4294967295.0L == 4294967295u && (long long)-0x1p63L == -9223372036854775807LL - 1);
static_assert((unsigned long long)0x1.fffffffffffffffep63L == 0xffffffffffffffffULL && (bool)0.0L == false);
static_assert((__int128)-0x1p127L == -(__int128)(((unsigned __int128)1 << 127) - 1) - 1);
static_assert((unsigned __int128)0x1.ffffffffffffffffffffffffffffp127L == ~(unsigned __int128)0 - ((unsigned __int128)1 << 15) + 1);
static_assert((__int128)1e38L == (__int128)10000000000000000000ULL * 10000000000000000000ULL);
static_assert((unsigned)-0.99L == 0 && (short)-32768.9L == -32768 && (char)0.5L == 0);
