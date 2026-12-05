// GNU classification and comparison built-ins (#1625): int __builtin_isinf(x), __builtin_isfinite(x),
// __builtin_isnormal(x), __builtin_fpclassify(nan, inf, normal, subnormal, zero, x) and the
// <math.h> comparison macros, constant-evaluated as GCC and Clang do.
static_assert(__is_same(decltype(__builtin_isinf(1.0f)), int));
static_assert(__is_same(decltype(__builtin_fpclassify(1, 2, 3, 4, 5, 1.0)), int));
static_assert(__is_same(decltype(__builtin_isgreater(1.0f, 2)), int));

constexpr double inf = __builtin_inf(), nan = __builtin_nan("");
constexpr double subnormal = 0x1p-1074, least_normal = 0x1p-1022;

static_assert(__builtin_isinf(inf) && __builtin_isinf(-inf) && __builtin_isinf(__builtin_inff()));
static_assert(!__builtin_isinf(1.0) && !__builtin_isinf(nan) && !__builtin_isinf(1e308));

static_assert(__builtin_isfinite(1.0f) && __builtin_isfinite(0.0) && __builtin_isfinite(subnormal));
static_assert(!__builtin_isfinite(inf) && !__builtin_isfinite(nan) && !__builtin_isfinite(-inf));

static_assert(__builtin_isnormal(1.0) && __builtin_isnormal(-least_normal) && __builtin_isnormal(1e308));
static_assert(!__builtin_isnormal(subnormal) && !__builtin_isnormal(0.0) && !__builtin_isnormal(inf) && !__builtin_isnormal(nan));
static_assert(__builtin_isnormal(0x1p-126f) && !__builtin_isnormal(0x1p-127f));
// No promotion: a float subnormal is classified as a float.
static_assert(!__builtin_isnormal(0x1p-130f) && __builtin_isnormal(double(0x1p-130f)));

static_assert(__builtin_fpclassify(10, 20, 30, 40, 50, nan) == 10);
static_assert(__builtin_fpclassify(10, 20, 30, 40, 50, -inf) == 20);
static_assert(__builtin_fpclassify(10, 20, 30, 40, 50, 1.5) == 30);
static_assert(__builtin_fpclassify(10, 20, 30, 40, 50, 1e-310) == 40);
static_assert(__builtin_fpclassify(10, 20, 30, 40, 50, -0.0) == 50);
static_assert(__builtin_fpclassify(10L, 20, 30, 40, 50, 0.0f) == 50);

static_assert(__builtin_isgreater(2.0, 1) && !__builtin_isgreater(1.0, 1.0) && !__builtin_isgreater(nan, 1.0));
static_assert(__builtin_isgreaterequal(1.0f, 1.0) && !__builtin_isgreaterequal(nan, nan));
static_assert(__builtin_isless(1, 2.0) && !__builtin_isless(1.0, nan));
static_assert(__builtin_islessequal(1.0, 1.0) && !__builtin_islessequal(2.0, 1.0));
static_assert(__builtin_islessgreater(1.0, 2.0) && !__builtin_islessgreater(1.0, 1.0) && !__builtin_islessgreater(nan, 1.0));
static_assert(__builtin_isunordered(nan, 1.0) && __builtin_isunordered(1.0f, nan) && !__builtin_isunordered(1.0, inf));
// The common type: 1 + 2^-30 is distinct from 1 as a double, not as a float.
static_assert(__builtin_isless(1.0f, 1.0 + 0x1p-30) && !__builtin_isless(1.0f, float(1.0 + 0x1p-30)));

template <class T> constexpr int classify(T x) { return __builtin_fpclassify(0, 1, 2, 3, 4, x); }
static_assert(classify(1.0f) == 2 && classify(0x1p-149f) == 3 && classify(__builtin_nanf("")) == 0);

#if __LDBL_MANT_DIG__ == 53 || __LDBL_MANT_DIG__ == 64
static_assert(__builtin_isnormal(1.0L) && __builtin_fpclassify(1, 2, 3, 4, 5, 0.0L) == 5);
static_assert(__builtin_isinf(__builtin_infl()) && !__builtin_isfinite(__builtin_nanl("")));
static_assert(__builtin_isless(1.0, 2.0L) && __builtin_isunordered(__builtin_nanl(""), 1));
#endif
#if __LDBL_MANT_DIG__ == 64
// 2^-16382 is x87's least normal number; below it, and every double subnormal, it is normal.
static_assert(__builtin_isnormal(0x1p-16382L) && !__builtin_isnormal(0x1p-16383L));
static_assert(__builtin_isnormal((long double)1e-310) && classify(0x1p-16383L) == 3);
#endif
