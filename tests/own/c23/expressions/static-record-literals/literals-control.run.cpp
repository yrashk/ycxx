// [basic.stc.static] and [stmt.dcl]. Named persistent aggregates.
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"
}

extern "C" int step(int delta)
{
    static Pair a = {0, 17};
    static Pair b = {0, 17};
    a.x = a.x + delta;
    return observe(&a, &b);
}

extern "C" int direct()
{
    static Pair value = {9, 0};
    return value.x;
}
