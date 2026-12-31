// [basic.stc.static] and [dcl.init.aggr]. Use the final values in declaration order.
// PEER: observer.c
// EXIT: 0
extern "C" {
#include "api.h"

int first(void)
{
    static Pair state = {0, 3};
    return inspect_first(&state);
}

int second(void)
{
    static Pair state = {13, -17};
    return inspect_second(&state);
}
}
