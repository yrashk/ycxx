// WG14 N3096 5.2.4.2.1, 7.1.2 and 7.10. Native Linux targets use LP64.
// REQUIRES: linux
// PARITY: #3424
#include <limits.h>
#if CHAR_BIT != 8 || BOOL_WIDTH != 1 || INT_WIDTH != 32
#error missing initial integer widths
#endif
#include <limits.h>

int main(void) {
    if (CHAR_BIT != CHAR_WIDTH || BOOL_WIDTH != 1 || MB_LEN_MAX < 1) return 1;
    if (sizeof(short) * CHAR_BIT != SHRT_WIDTH || sizeof(int) * CHAR_BIT != INT_WIDTH) return 2;
    if (sizeof(long) * CHAR_BIT != LONG_WIDTH || sizeof(long long) * CHAR_BIT != LLONG_WIDTH) return 3;
    if (CHAR_MIN != (char)CHAR_MIN || CHAR_MAX != (char)CHAR_MAX) return 4;
    if (SCHAR_MIN != -SCHAR_MAX - 1 || SHRT_MIN != -SHRT_MAX - 1) return 5;
    if (INT_MIN != -INT_MAX - 1 || LONG_MIN != -LONG_MAX - 1L) return 6;
    if (LLONG_MIN != -LLONG_MAX - 1LL) return 7;
    if (UCHAR_MAX + 1 != 256 || USHRT_MAX + 1 != 65536) return 8;
    if (UINT_MAX + 1U != 0 || ULONG_MAX + 1UL != 0 || ULLONG_MAX + 1ULL != 0) return 9;
    return 0;
}
