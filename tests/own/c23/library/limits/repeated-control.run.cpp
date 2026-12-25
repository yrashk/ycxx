// [climits.syn]. Repeated inclusion preserves the ordinary integer limits.
#include <limits.h>
#include <limits.h>

int main() {
    if (CHAR_BIT < 8 || MB_LEN_MAX < 1) return 1;
    if (INT_MIN != -INT_MAX - 1 || LONG_MIN != -LONG_MAX - 1L) return 2;
    if (LLONG_MIN != -LLONG_MAX - 1LL) return 3;
    if (UINT_MAX + 1U != 0 || ULONG_MAX + 1UL != 0 || ULLONG_MAX + 1ULL != 0) return 4;
    return 0;
}
