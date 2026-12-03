// GNU's type-generic classification built-ins and the long double constants of
// docs/EXTENSIONS.md on aarch64-linux-gnu's binary128 long double (#1997), in constant evaluation.
// A signaling NaN is classified from its bits, never quieted first. Expected encodings come from
// GCC 14 for aarch64-linux-gnu.
// FLAGS: --target=aarch64-unknown-linux-gnu
// XFAIL: gcc GCC selects its target without --target
struct Words {
  unsigned long long lo, hi;
};
constexpr long double of(unsigned long long hi, unsigned long long lo) { return __builtin_bit_cast(long double, Words{lo, hi}); }
constexpr bool is(long double x, unsigned long long hi, unsigned long long lo) {
  const Words w = __builtin_bit_cast(Words, x);
  return w.hi == hi && w.lo == lo;
}

constexpr long double zero = 0.0L, negative_zero = -0.0L, one = 1.0L;
constexpr long double least = of(0, 1), largest_subnormal = of(0x0000ffffffffffff, ~0ull), largest = of(0x7ffeffffffffffff, ~0ull);
constexpr long double infinity = __builtin_infl(), quiet = __builtin_nanl(""), signaling = __builtin_nansl("");
constexpr long double payload = __builtin_nanl("0x123"), negative_quiet = -__builtin_nanl("");
constexpr long double low_signaling = of(0x7fff000000000000, 1), high_signaling = of(0x7fff7fffffffffff, ~0ull);
constexpr long double negative_signaling = of(0xffff000000000000, 5);

static_assert(is(infinity, 0x7fff000000000000, 0) && is(__builtin_huge_vall(), 0x7fff000000000000, 0));
static_assert(is(quiet, 0x7fff800000000000, 0) && is(payload, 0x7fff800000000000, 0x123));
static_assert(is(__builtin_nanl("0xffffffffffffffff"), 0x7fff800000000000, ~0ull) && is(__builtin_nanl("010"), 0x7fff800000000000, 8));
static_assert(is(signaling, 0x7fff400000000000, 0) && is(negative_quiet, 0xffff800000000000, 0));
// A payload wider than the significand below the quiet bit keeps its low bits, as GCC's does.
static_assert(is(__builtin_nanl("0x10000000000000001"), 0x7fff800000000001, 1) && is(__builtin_nanl("18446744073709551617"), 0x7fff800000000001, 1));
static_assert(is(__builtin_nanl("0x10000000000000000000000000001"), 0x7fff800000000000, 1));
static_assert(is(__builtin_nanl("0x80000000000000000000000000000005"), 0x7fff800000000000, 5));
static_assert(__builtin_bit_cast(unsigned long long, __builtin_nan("0x10000000000000001")) == 0x7ff8000000000001);

static_assert(!__builtin_isnan(zero) && !__builtin_isnan(least) && !__builtin_isnan(largest) && !__builtin_isnan(-infinity));
static_assert(__builtin_isnan(quiet) && __builtin_isnan(signaling) && __builtin_isnan(negative_quiet));
static_assert(__builtin_isnan(low_signaling) && __builtin_isnan(high_signaling) && __builtin_isnan(negative_signaling));

static_assert(__builtin_issignaling(signaling) && __builtin_issignaling(low_signaling) && __builtin_issignaling(high_signaling));
static_assert(__builtin_issignaling(negative_signaling));
static_assert(!__builtin_issignaling(quiet) && !__builtin_issignaling(payload) && !__builtin_issignaling(negative_quiet));
static_assert(!__builtin_issignaling(infinity) && !__builtin_issignaling(largest) && !__builtin_issignaling(zero));
static_assert(!__builtin_issignaling(largest_subnormal));

static_assert(!__builtin_signbit(zero) && __builtin_signbit(negative_zero) && __builtin_signbit(-least));
static_assert(__builtin_signbit(-infinity) && !__builtin_signbit(infinity) && __builtin_signbit(negative_quiet));
static_assert(__builtin_signbit(negative_signaling) && !__builtin_signbit(signaling) && __builtin_signbit(-one));

// Sign-bit operations keep a NaN's payload and do not quiet it.
static_assert(is(__builtin_fabsl(negative_zero), 0, 0) && is(__builtin_fabsl(-largest), 0x7ffeffffffffffff, ~0ull));
static_assert(is(__builtin_fabsl(negative_signaling), 0x7fff000000000000, 5) && is(-signaling, 0xffff400000000000, 0));

// [conv.bool]: the zeros are false, everything else true.
constexpr bool truth(long double x) { return x; }
static_assert(!truth(zero) && !truth(negative_zero) && truth(least) && truth(quiet) && truth(infinity));
static_assert(sizeof(int[__builtin_isnan(quiet) + 1]) == 2 * sizeof(int));
