// [cpp.predefined], [support.limits]: GCC's long double limit macros for aarch64-linux-gnu's
// binary128 long double (#1997), spelled with 36 significant digits as GCC 14 spells them, denote
// the format's exact limits.
// FLAGS: --target=aarch64-unknown-linux-gnu
// XFAIL: gcc GCC selects its target without --target
static_assert(__LDBL_MAX__ == 0x1.ffffffffffffffffffffffffffffp16383L && __LDBL_NORM_MAX__ == __LDBL_MAX__);
static_assert(__LDBL_MIN__ == 0x1p-16382L && __LDBL_EPSILON__ == 0x1p-112L && __LDBL_DENORM_MIN__ == 0x1p-16494L);
static_assert(__LDBL_MANT_DIG__ == 113 && __LDBL_DIG__ == 33 && __LDBL_DECIMAL_DIG__ == 36);
static_assert(__LDBL_MIN_EXP__ == -16381 && __LDBL_MAX_EXP__ == 16384);
static_assert(__LDBL_MIN_10_EXP__ == -4931 && __LDBL_MAX_10_EXP__ == 4932);
static_assert(__LDBL_HAS_DENORM__ && __LDBL_HAS_INFINITY__ && __LDBL_HAS_QUIET_NAN__);
static_assert(1.0L + __LDBL_EPSILON__ > 1.0L && 1.0L + __LDBL_EPSILON__ / 2 == 1.0L);
static_assert(__LDBL_DENORM_MIN__ / 2 == 0 && __LDBL_MIN__ / 2 > 0);
