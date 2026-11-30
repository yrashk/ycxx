// GNU classification built-ins: int __builtin_isnan(x), __builtin_issignaling(x),
// __builtin_signbit(x), type-generic over the floating types.
static_assert(__is_same(decltype(__builtin_isnan(1.0f)), int));
static_assert(__is_same(decltype(__builtin_issignaling(1.0)), int));
static_assert(__is_same(decltype(__builtin_signbit(1.0)), int));

static_assert(!__builtin_isnan(1.0));
static_assert(!__builtin_isnan(__builtin_inf()));
static_assert(__builtin_isnan(__builtin_nan("")));
static_assert(__builtin_isnan(__builtin_nanf("")));
static_assert(__builtin_isnan(-__builtin_nan("")));

static_assert(!__builtin_issignaling(1.0f));
static_assert(!__builtin_issignaling(__builtin_inf()));
static_assert(!__builtin_issignaling(__builtin_nan("")));
static_assert(!__builtin_issignaling(__builtin_bit_cast(float, 0x7fc00000u)));
static_assert(__builtin_issignaling(__builtin_bit_cast(float, 0x7fa00000u)));
static_assert(__builtin_issignaling(__builtin_bit_cast(float, 0xff800001u)));
static_assert(__builtin_issignaling(__builtin_bit_cast(double, 0x7ff0000000000001ULL)));
static_assert(__builtin_issignaling(__builtin_bit_cast(double, 0xfff7ffffffffffffULL)));
static_assert(!__builtin_issignaling(__builtin_bit_cast(double, 0x7ff8000000000000ULL)));
static_assert(!__builtin_issignaling(__builtin_bit_cast(double, 0x7ff0000000000000ULL)));
static_assert(__builtin_isnan(__builtin_bit_cast(double, 0x7ff0000000000001ULL)));

static_assert(__builtin_signbit(-1.0));
static_assert(__builtin_signbit(-0.0f));
static_assert(!__builtin_signbit(0.0));
static_assert(!__builtin_signbit(2.0f));
static_assert(__builtin_signbit(-__builtin_nan("")));
static_assert(!__builtin_signbit(__builtin_nan("")));

// No promotion: a float operand is classified as a float.
constexpr const float negative_zero = -0.0f;
static_assert(__builtin_signbit(negative_zero));

template <class T> constexpr bool nan_of(T x) { return __builtin_isnan(x); }
static_assert(nan_of(__builtin_nanf("")) && !nan_of(3.0));

// long double is binary64 on Apple arm64; x87 and binary128 formats are not supported yet.
#if __LDBL_MANT_DIG__ == 53
static_assert(__is_same(decltype(__builtin_isnan(1.0L)), int));
static_assert(__builtin_isnan(-__builtin_nanl("")) && !__builtin_signbit(__builtin_nanl("")));
static_assert(__builtin_signbit(-0.0L) && !__builtin_issignaling(__builtin_nanl("")));
#endif
