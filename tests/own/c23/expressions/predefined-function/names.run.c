// N3096 6.4.2.2, 6.3.2.1 and 6.5.3.4. The array persists across calls.
// PEER: observer.cpp
// EXIT: 0
#include "api.h"

static int verify(int i) {
    if (i)
        report(i, 1, sizeof(__func__), __func__);
    return i;
}

int exercise(int i, const char *text) {
    report(i, 2, sizeof(__func__), __func__);
    report(i, 3, sizeof("literal"), "literal");
    report(i, 4, 0, text);
    return verify(i);
}
