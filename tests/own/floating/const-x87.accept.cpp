// REQUIRES: linux
// PARITY: by design: x86-64 Linux's long double is x87 extended (#645); Apple arm64's is binary64, which lit-long-double covers.
// [expr.const], [conv.double], [conv.fpint], [expr.rel]: constant evaluation compares and
// converts x87 values, rounding to nearest, ties to even, as the hardware does.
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
