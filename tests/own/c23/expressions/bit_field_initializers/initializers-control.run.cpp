// [class.bit] and [dcl.init.aggr]. Initialize the final values in member order.
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"

int submit(unsigned int n, int d) {
    Reading positional{n, d, 113, -47};
    Reading empty{};
    Reading designated{0, d, n, 73};
    Reading literal{n, -31, 89};
    return observe(&positional, &empty, &designated, &literal);
}
}
