// GNU compatibility probe (#4709). Link with observer.cpp.
// Compile with -DEXPECT_SIGNATURE=1 for Clang and YCXX -fcompat=clang.
#include "api.h"

static int verify(int i) {
    if (i)
#ifdef EXPECT_SIGNATURE
        report(i, 5, sizeof(__extension__ __PRETTY_FUNCTION__), __extension__ __PRETTY_FUNCTION__);
#else
        report(i, 1, sizeof(__extension__ __PRETTY_FUNCTION__), __extension__ __PRETTY_FUNCTION__);
#endif
    return i;
}

int exercise(int i, const char *text) {
    report(i, 2, sizeof(__func__), __func__);
    report(i, 3, sizeof("literal"), "literal");
    report(i, 4, 0, text);
    return verify(i);
}
