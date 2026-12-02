// [lex.fcon]/3, [basic.fundamental]/12: aarch64-linux-gnu's long double is IEEE binary128 (AAPCS64
// §5.1.2), and a literal is its exact value rounded to nearest, ties to even (#1997). Expected
// encodings come from GCC 14 for aarch64-linux-gnu.
// FLAGS: --target=aarch64-unknown-linux-gnu
// XFAIL: gcc GCC selects its target without --target
struct Words {
  unsigned long long lo, hi;
};
constexpr bool is(long double x, unsigned long long hi, unsigned long long lo) {
  const Words w = __builtin_bit_cast(Words, x);
  return w.hi == hi && w.lo == lo;
}

static_assert(is(1.0L, 0x3fff000000000000, 0) && is(-2.5L, 0xc000400000000000, 0) && is(3.0L, 0x4000800000000000, 0));
static_assert(is(0.1L, 0x3ffb999999999999, 0x999999999999999a) && is(0.3L, 0x3ffd333333333333, 0x3333333333333333));
static_assert(is(1e4932L, 0x7ffeae596552b8fd, 0xed99d037e3d04b75));
static_assert(is(123456789012345678901234567890123456789.0L, 0x407d7383a6958057, 0xfb16ab7e8ca2b8e6));
static_assert(is(1.23456789e300L, 0x43e3d7ee8bcaf283, 0xa5eddb4f61a43228));
static_assert(is(9.87654321e-300L, 0x3c1da74fe201ea4b, 0x156914ff4d9e13cb));
static_assert(is(0x1.23456789abcdef0123456789abcdp+100L, 0x406323456789abcd, 0xef0123456789abcd));
static_assert(is(0.0L, 0, 0) && is(-0.0L, 0x8000000000000000, 0) && is(0x0p99999L, 0, 0));

// The largest finite value, and the boundary above it: a value at least halfway to 2^16384 is an
// infinity (and out of range; binary128-out-of-range covers the diagnostic).
static_assert(is(1.18973149535723176508575932662800702e+4932L, 0x7ffeffffffffffff, 0xffffffffffffffff));
static_assert(is(1.18973149535723176508575932662800707e+4932L, 0x7ffeffffffffffff, 0xffffffffffffffff));
static_assert(is(0x1.ffffffffffffffffffffffffffffp16383L, 0x7ffeffffffffffff, 0xffffffffffffffff));
static_assert(is(0x1.ffffffffffffffffffffffffffff7ffp16383L, 0x7ffeffffffffffff, 0xffffffffffffffff));

// The least normal and the subnormal values: 2^-16494 is the least; half of it is a tie and
// rounds to even, zero; anything above half rounds up to it.
static_assert(is(3.36210314311209350626267781732175260e-4932L, 0x0001000000000000, 0));
static_assert(is(0x1p-16382L, 0x0001000000000000, 0) && is(0x0.ffffffffffffffffffffffffffffp-16382L, 0x0000ffffffffffff, 0xffffffffffffffff));
static_assert(is(0x1.ffffffffffffffffffffffffffffp-16383L, 0x0001000000000000, 0));  // a tie, to the even least normal
static_assert(is(6.47517511943802511092443895822764655e-4966L, 0, 1) && is(0x1p-16494L, 0, 1));
static_assert(is(0x1p-16495L, 0, 0) && is(0x1.0000001p-16495L, 0, 1) && is(0x1p-16496L, 0, 0));
static_assert(is(0x1.8p-16494L, 0, 2) && is(0x1.4p-16493L, 0, 2) && is(0x1.cp-16493L, 0, 4));  // ties to even
static_assert(is(1e-4950L, 0, 0x00057c9647e1a018) && is(4e-4966L, 0, 1) && is(3e-4966L, 0, 0));

// Halfway between 1 and its successor, 1 + 2^-112: to even, below; just above it, up; and the
// tie above 1 + 2^-112, to even, above.
static_assert(is(0x1.00000000000000000000000000008p0L, 0x3fff000000000000, 0));
static_assert(is(0x1.000000000000000000000000000080000000001p0L, 0x3fff000000000000, 1));
static_assert(is(0x1.00000000000000000000000000018p0L, 0x3fff000000000000, 2));
static_assert(is(1.00000000000000000000000000000000009629649721936179265279889712924636592690508241076940976199693977832794189453125L,
                 0x3fff000000000000, 0));
static_assert(is(1.00000000000000000000000000000000009629649721936179265279889712924636592690508241076940976199693977832794189453126L,
                 0x3fff000000000000, 1));
static_assert(is(1.00000000000000000000000000000000028888949165808537795839669138773909778071524723230822928599081933498382568359375L,
                 0x3fff000000000000, 2));
static_assert(is(1.00000000000000000000000000000000028888949165808537795839669138773909778071524723230822928599081933498382568359374L,
                 0x3fff000000000000, 1));

// The same value in every spelling.
static_assert(0x1p-1L == 0.5L && 1e1L == 10.0L && 0x.8p1L == 1.0L && 1'000.000'1e-3L == 1.0000001L);
