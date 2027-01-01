// [dcl.init.aggr], [conv.func] and [conv.ptr]. Spell each final callback in declaration order.
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"

int submit(int n)
{
    Action direct{n, advance, 11};
    Action omitted{0, nullptr, n};
    Action empty{7, nullptr, 0};
    Action cleared{0, nullptr, 19};
    Action replaced{-3, retreat, n};
    return inspect(&direct, &omitted, &empty, &cleared, &replaced);
}
}
