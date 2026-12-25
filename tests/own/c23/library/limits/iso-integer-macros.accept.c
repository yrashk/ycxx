// WG14 N3096 5.2.4.2.1p1-4 and N3220 5.2.5.3.2p1-4, 7.10p1,3.
// REQUIRES: linux
// PARITY: #3424

#include <limits.h>

#if BOOL_WIDTH != 1 || CHAR_BIT != 8 || CHAR_WIDTH != CHAR_BIT \
    || SCHAR_WIDTH != CHAR_BIT || UCHAR_WIDTH != CHAR_BIT
#error unexpected bool or character width
#endif
#if SHRT_WIDTH != 16 || USHRT_WIDTH != SHRT_WIDTH \
    || INT_WIDTH != 32 || UINT_WIDTH != INT_WIDTH \
    || LONG_WIDTH != 64 || ULONG_WIDTH != LONG_WIDTH \
    || LLONG_WIDTH != 64 || ULLONG_WIDTH != LLONG_WIDTH
#error unexpected standard integer width
#endif

#if SCHAR_MAX != 127 || SCHAR_MIN != (-127 - 1) || UCHAR_MAX != 255 \
    || !defined(CHAR_MIN) || !defined(CHAR_MAX)
#error unexpected signed or unsigned char limits
#endif
#if !((CHAR_MIN == SCHAR_MIN && CHAR_MAX == SCHAR_MAX) \
      || (CHAR_MIN == 0 && CHAR_MAX == UCHAR_MAX))
#error plain char limits must match its signedness
#endif
#if SHRT_MAX != 32767 || SHRT_MIN != (-32767 - 1) || USHRT_MAX != 65535 \
    || INT_MAX != 2147483647 || INT_MIN != (-2147483647 - 1) || UINT_MAX != 4294967295U
#error unexpected short or int limits
#endif
#if LONG_MAX != 9223372036854775807L || LONG_MIN != (-9223372036854775807L - 1L) \
    || ULONG_MAX != 18446744073709551615UL \
    || LLONG_MAX != 9223372036854775807LL || LLONG_MIN != (-9223372036854775807LL - 1LL) \
    || ULLONG_MAX != 18446744073709551615ULL
#error unexpected long or long long limits
#endif
#if MB_LEN_MAX < 1
#error MB_LEN_MAX must be at least one
#endif

extern int c23_limits_iso_integer_macros;
