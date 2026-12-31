// [basic.stc.static] and [stmt.dcl]. Initialization happens once per declaration.
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"
}

extern "C" int visit(int delta)
{
    static int a = 3;
    static int b = 3;
    a = a + delta;
    return compare(&a, &b);
}

extern "C" int direct()
{
    static int value = 5;
    return value;
}
