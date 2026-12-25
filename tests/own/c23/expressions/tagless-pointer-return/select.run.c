// N3096 6.3.2.1p2, 6.5.16.1p1, and 6.8.6.4p3.
// PEER: observer.cpp
// EXIT: 0

#include "types.h"

typedef Cargo Result;
Result *select_next(Cargo *first, CargoRef const next)
{
    return next;
}

ConstCargoRef select_const(ConstCargoRef first, const Cargo *const next)
{
    return next;
}
