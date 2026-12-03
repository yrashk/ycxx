// [expr.add], [expr.mul], [expr.unary.op], [expr.rel], [expr.eq]: binary128 long double arithmetic
// and comparisons in constant evaluation on aarch64-linux-gnu (#1997), rounded to nearest, ties to
// even, with IEEE 754's signed zeros, subnormals and infinities. Expected values come from GCC 14
// for aarch64-linux-gnu.
// FLAGS: --target=aarch64-unknown-linux-gnu
// XFAIL: gcc GCC selects its target without --target
struct Words {
  unsigned long long lo, hi;
};
constexpr bool is(long double x, unsigned long long hi, unsigned long long lo) {
  const Words w = __builtin_bit_cast(Words, x);
  return w.hi == hi && w.lo == lo;
}
constexpr long double max = 0x1.ffffffffffffffffffffffffffffp16383L, least_normal = 0x1p-16382L, least = 0x1p-16494L;
constexpr long double inf = __builtin_infl();

static_assert(is(1.0L / 3, 0x3ffd555555555555, 0x5555555555555555) && is(2.0L / 3, 0x3ffe555555555555, 0x5555555555555555));
static_assert(is(0.1L + 0.2L, 0x3ffd333333333333, 0x3333333333333334) && 0.1L + 0.2L != 0.3L);
static_assert(is(0.1L * 3, 0x3ffd333333333333, 0x3333333333333334) && is(1.0L - 0.9L, 0x3ffb999999999999, 0x9999999999999998));
static_assert(1.0L + 0x1p-112L > 1.0L && 1.0L + 0x1p-113L == 1.0L && 1.0L + 0x1.0000000000001p-113L > 1.0L);
static_assert(is(1.0L + 0x1p-113L + 0x1p-113L, 0x3fff000000000000, 0) && is(1.0L + 3 * 0x1p-113L, 0x3fff000000000000, 2));
static_assert(is(-1.0L - 0x1p-113L, 0xbfff000000000000, 0) && is(1.0L - 0x1p-114L, 0x3fff000000000000, 0));
static_assert(is(1.0L - 0x1p-113L, 0x3ffeffffffffffff, 0xffffffffffffffff));
static_assert(is(123456789.0L * 987654321.0L, 0x4037b13114fbff53, 0x8500000000000000));
static_assert(1e4000L / 1e-900L < inf && 1e4000L / 1e-1000L == inf && -1e4000L * 1e1000L == -inf);

// Signed zeros (IEEE 754 §6.3).
static_assert(is(1.0L - 1.0L, 0, 0) && is(-1.0L + 1.0L, 0, 0) && is(-0.0L + -0.0L, 0x8000000000000000, 0));
static_assert(is(-0.0L + 0.0L, 0, 0) && is(-0.0L - 0.0L, 0x8000000000000000, 0) && is(0.0L - 0.0L, 0, 0));
static_assert(is(-1.0L * 0.0L, 0x8000000000000000, 0) && is(-0.0L * -0.0L, 0, 0) && is(0.0L / -5, 0x8000000000000000, 0));
static_assert(is(-least * 0.5L, 0x8000000000000000, 0) && is(1.0L / -inf, 0x8000000000000000, 0));

// Overflow to an infinity, and the infinities' arithmetic. GCC rejects the overflow of finite
// operands in constant evaluation, and -fcompat=gcc follows it (docs/compatibility.toml,
// constexpr-float-overflow).
static_assert(is(max * 2, 0x7fff000000000000, 0) && is(-max - max, 0xffff000000000000, 0) && is(max + max, 0x7fff000000000000, 0));
static_assert(is(max + 0x1p16269L, 0x7ffeffffffffffff, ~0ull) && is(max + 0x1p16270L, 0x7fff000000000000, 0));  // a tie, to even above
static_assert(inf + 1 == inf && -inf * 2 == -inf && inf / 1e4000L == inf && 1 / inf == 0 && inf + inf == inf);

// Underflow to subnormals, exactly or rounded; a tie rounds to even.
static_assert(is(least_normal / 2, 0x0000800000000000, 0) && is(least_normal - least, 0x0000ffffffffffff, ~0ull));
static_assert(is(least * 3 / 2, 0, 2) && is(least * 5 / 2, 0, 2) && is(least * 7 / 4, 0, 2) && is(least / 2, 0, 0));
static_assert(is(least_normal * 0x1.0000000000000000000000000001p-1L, 0x0000800000000000, 0));
static_assert(is(least_normal * 0x1.0000000000000000000000000003p-1L, 0x0000800000000000, 2));
static_assert(is(least * 0x1p112L, 0x0001000000000000, 0) && least_normal / 0x1p112L == least);

// Unary minus and the comparisons.
static_assert(is(-(1.0L), 0xbfff000000000000, 0) && is(-(0.0L), 0x8000000000000000, 0) && is(+-2.0L, 0xc000000000000000, 0));
static_assert(-0.0L == 0.0L && !(-0.0L < 0.0L) && least > 0 && -least < 0 && max > 1e4931L && -max < -1e4931L);
static_assert(1.0L + 0x1p-112L != 1.0L && 0x1p-16494L < 0x1p-16493L && inf > max && -inf < -max && 2 >= 1.5L);
static_assert(1.0L < 1.0L + 0x1p-112L && 1.0L + 0x1p-112L <= 1.0L + 0x1p-112L);

// Compound assignment, increment and mixed operands use the usual arithmetic conversions.
constexpr long double sum(int n) {
  long double s = 0;
  for (int i = 1; i <= n; ++i) s += 1.0L / i;
  return s;
}
static_assert(is(sum(10), 0x400076e86e86e86e, 0x86e86e86e86e86e8));
constexpr long double step() {
  long double x = 0.5L;
  ++x;
  x *= 3;
  x -= 0.5f;
  x /= 2.0;
  return x--;
}
static_assert(step() == 2.0L && 1 + 0.5L == 1.5L && 0.5f * 3.0L == 1.5L);
