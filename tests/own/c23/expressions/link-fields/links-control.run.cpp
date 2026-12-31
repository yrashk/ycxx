// [dcl.init.aggr]. Initialize the final member values in declaration order.
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"

int connect(Link *prior, int *data)
{
    Link link = {0, prior, data, 19};
    return inspect(&link);
}

int clear(Link *)
{
    Link link = {7, nullptr};
    return inspect(&link);
}
}
