// REQUIRES: linux-x86_64
// PARITY: by design: x86-64 Linux's long double is x87 extended (#645); AArch64 Linux's is binary128 (binary128-*); Apple arm64's is binary64, which lit-long-double covers.
// [expr.const], [conv.double], [conv.fpint], [expr.rel]: constant evaluation compares, converts
// and computes with x87 values, rounding to nearest, ties to even, as the hardware does.
static_assert(1.0L == 1 && 0.5L < 1 && -0.0L == 0.0L && 2 >= 1.5L);
static_assert(!(__builtin_nanl("") == __builtin_nanl("")) && __builtin_nanl("") != 1.0L);
static_assert(!(__builtin_nanl("") < 1.0L) && !(__builtin_nanl("") >= 1.0L));
static_assert(-__builtin_infl() < -1e4000L && 1e4000L > 1e300 && 0x1p-16445L > 0);

static_assert((double)0.1L == 0.1 && (float)0.1L == 0.1f);
static_assert((long double)0.1 != 0.1L && (long double)0.1f == 0.1f);
static_assert(0x1.0000000000000002p0L > 1.0L && (double)0x1.0000000000000002p0L == 1.0);
static_assert((double)0x1.00000000000008p0L == 1.0);                  // a tie, to even below
static_assert((double)0x1.00000000000018p0L == 0x1.0000000000002p0);  // a tie, to even above
static_assert((double)0x1p-1075L == 0.0 && (double)0x1.8p-1075L == 0x1p-1074);
static_assert((double)0x1p1024L == __builtin_inf() && (float)-0x1p128L == -__builtin_inff());

static_assert((long long)-2.75L == -2 && (unsigned)4294967295.0L == 4294967295u);
static_assert((unsigned long long)0x1.fffffffffffffffep63L == 0xffffffffffffffffULL);
static_assert((long double)0xffffffffffffffffULL == 0x1.fffffffffffffffep63L);
static_assert((long double)(-9223372036854775807LL - 1) == -0x1p63L);

constexpr bool truth(long double x) { return x; }
static_assert(truth(1.0L) && !truth(-0.0L) && truth(__builtin_nanl("")) && truth(0x1p-16445L));
static_assert(__builtin_fabsl(-2.0L) == 2.0L && -(-3.0L) == 3);

// [expr.add], [expr.mul]: arithmetic rounds to 64 significant bits, to nearest, ties to even, with
// IEEE 754's signed zeros and subnormals (#1908, #1997). The encodings are GCC 16's.
struct Raw { unsigned long long lo; unsigned short hi; unsigned char pad[6]; };
constexpr bool encodes(long double x, unsigned long long lo, unsigned short hi) {
  const Raw r = __builtin_bit_cast(Raw, x);
  return r.lo == lo && r.hi == hi;
}
static_assert(encodes(0.1L + 0.2L, 0x999999999999999a, 0x3ffd) && encodes(1.0L / 3, 0xaaaaaaaaaaaaaaab, 0x3ffd));
static_assert(encodes(123456789.0L * 987654321.0L, 0xd8988a7dffa9c280, 0x4037) && encodes(1.0L - 0.1L, 0xe666666666666666, 0x3ffe));
static_assert(1.0L + 0x1p-63L > 1.0L && 1.0L + 0x1p-64L == 1.0L && 1.0L + 0x1.8p-64L > 1.0L && 1.0L + 0x1p-64L * 3 > 1.0L);
static_assert(encodes(1.0L - 1.0L, 0, 0) && encodes(-0.0L + -0.0L, 0, 0x8000) && encodes(-1.0L * 0.0L, 0, 0x8000));
static_assert(encodes(0x1p-16382L / 4, 0x2000000000000000, 0) && encodes(0x1p-16445L * 3 / 2, 2, 0));
constexpr long double third = 1.0L / 3;
static_assert(third * 3 == 1.0L);
static_assert(-(-3.0L) == 3 && 2.5L * 4 == 10 && 7.0L / 2 == 3.5L && 1e4000L * 1e-4000L > 0.99L);

// [conv.fpint]: to and from the 128-bit integers (an extension, so spelled through __extension__).
__extension__ typedef __int128 i128;
__extension__ typedef unsigned __int128 u128;
static_assert((long double)(u128)-1 == 0x1p128L && (u128)0x1p100L == (u128)1 << 100);
static_assert((i128)-0x1.fffffffffffffffep126L == -(((i128)0xffffffffffffffff) << 63));

// GCC's `__builtin_nansl("")`: a signaling NaN.
static_assert(encodes(__builtin_nansl(""), 0xa000000000000000, 0x7fff) && __builtin_issignaling(__builtin_nansl("")));
