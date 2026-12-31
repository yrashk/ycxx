// [dcl.init.aggr] and [class.union]. Explicitly activate the first member even for zero.
// PEER: observer.c
// EXIT: 0
extern "C" {
#include "api.h"

int cleared()
{
    Count item = {0};
    return inspect_count(&item);
}

int positional(int n)
{
    Count item = {n - 7};
    return inspect_count(&item);
}

int designated(int n)
{
    Count item = {n + 13};
    return inspect_count(&item);
}

int converted(int n)
{
    Byte item = {static_cast<unsigned char>(n)};
    return inspect_byte(&item);
}
}
