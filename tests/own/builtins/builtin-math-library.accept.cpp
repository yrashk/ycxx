// The <math.h> builtins for float, double and long double (#1625): each `__builtin_f` is the C
// library's function `f`, with its result type and ordinary argument conversions.
#if !__has_builtin(__builtin_acosl) || !__has_builtin(__builtin_fma) || !__has_builtin(__builtin_llroundf)
#error the <math.h> builtins are unavailable
#endif

struct ToLong { operator long double() const; };

static_assert(__is_same(decltype(__builtin_acosf(1)), float));
static_assert(__is_same(decltype(__builtin_acos(1.0f)), double));
static_assert(__is_same(decltype(__builtin_acosl(1.0)), long double));
static_assert(__is_same(decltype(__builtin_acosl(ToLong{})), long double));
static_assert(__is_same(decltype(__builtin_atan2l(1, 2.0f)), long double));
static_assert(__is_same(decltype(__builtin_fmal(1, 2, 3)), long double));
static_assert(__is_same(decltype(__builtin_sqrtf(2.0)), float));
static_assert(__is_same(decltype(__builtin_tgammal(2.0L)), long double));

// The functions whose parameters or results are not all of the one floating type.
int e;
float f;
double d;
long double l;
static_assert(__is_same(decltype(__builtin_frexpl(1.0L, &e)), long double));
static_assert(__is_same(decltype(__builtin_modff(1.0f, &f)), float));
static_assert(__is_same(decltype(__builtin_modf(1.0, &d)), double));
static_assert(__is_same(decltype(__builtin_modfl(1.0L, &l)), long double));
static_assert(__is_same(decltype(__builtin_remquol(1.0L, 2.0L, &e)), long double));
static_assert(__is_same(decltype(__builtin_ldexpl(1.0L, 3)), long double));
static_assert(__is_same(decltype(__builtin_scalblnf(1.0f, 3L)), float));
static_assert(__is_same(decltype(__builtin_nexttowardf(1.0f, 2.0L)), float));
static_assert(__is_same(decltype(__builtin_ilogbl(8.0L)), int));
static_assert(__is_same(decltype(__builtin_lroundl(2.5L)), long));
static_assert(__is_same(decltype(__builtin_llrint(2.5)), long long));

// A template picks the spelling for its type, as libycxx's <cmath> does.
template <class T> T arc_cosine(T x) {
  if constexpr (__is_same(T, float))
    return __builtin_acosf(x);
  else if constexpr (__is_same(T, double))
    return __builtin_acos(x);
  else
    return __builtin_acosl(x);
}
long double use(long double x) { return arc_cosine(x) + arc_cosine(1.0) + arc_cosine(1.0f); }
