// [conv.lval] and [expr.ref]. Give the initial object a name in C++.
// PEER: observer.c
// EXIT: 0
extern "C" {
#include "api.h"

static Pair initial = {7, 13};
Pair *current = &initial;

int direct() { return current->value; }

int copied()
{
    const Pair *view = current;
    return view->key;
}

int imported() { return external->value; }

int identity()
{
    Pair *p = current;
    return same(p);
}
}
