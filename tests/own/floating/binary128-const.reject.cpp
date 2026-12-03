// [expr.const], [expr.pre]/4, [expr.mul]/4, [conv.fpint]/1: on aarch64-linux-gnu's binary128 long
// double (#1997), a division by zero, an operation without a mathematically defined result (a new
// NaN, or a NaN operand's, docs/compatibility.toml constexpr-nan-operand) and a conversion to an
// integer type that cannot represent the truncated value are not core constant expressions.
// FLAGS: --target=aarch64-unknown-linux-gnu
// XFAIL: gcc GCC selects its target without --target
constexpr long double inf = __builtin_infl(), zero = 0.0L;
constexpr long double a = 1.0L / zero; //! error
constexpr long double b = 0.0L / zero; //! error
constexpr long double c = inf - inf; //! error
constexpr long double d = zero * inf; //! error
constexpr long double e = inf / inf; //! error
constexpr long double f = __builtin_nanl("") + 1.0L; //! error
constexpr int g = 0x1p31L; //! error
constexpr unsigned h = -1.0L; //! error
constexpr __int128 i = 0x1p127L; //! error
constexpr unsigned __int128 j = 0x1p128L; //! error
constexpr long long k = __builtin_nanl(""); //! error
constexpr long long l = -inf; //! error
constexpr long double fine = inf + inf;
constexpr int also_fine = -0x1p31L;
constexpr unsigned __int128 still_fine = 0x1.ffffffffffffffffffffffffffffp127L;
