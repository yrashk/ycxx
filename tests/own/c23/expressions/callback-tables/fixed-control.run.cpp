// [conv.func], [dcl.init.aggr] and [basic.start.static]. Spell out the final slots.
// PEER: observer.c
// EXIT: 0
extern "C" {
#include "api.h"

static int bump(int x)
{
    return x + 17;
}

Hook hooks[8] = {imported, 0, nullptr, nullptr, &imported, &bump, nullptr, alternate};
Hook vacant[3];
Hook const fixed[2] = {&imported, nullptr};
}
