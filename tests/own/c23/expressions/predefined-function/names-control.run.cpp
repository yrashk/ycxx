// [dcl.fct.def.general], [conv.array] and [expr.sizeof].
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"

static int verify(int i) {
    static const char name[] = "verify";
    if (i)
        report(i, 1, sizeof(name), name);
    return i;
}

int exercise(int i, const char *text) {
    static const char name[] = "exercise";
    report(i, 2, sizeof(name), name);
    report(i, 3, sizeof("literal"), "literal");
    report(i, 4, 0, text);
    return verify(i);
}
}
