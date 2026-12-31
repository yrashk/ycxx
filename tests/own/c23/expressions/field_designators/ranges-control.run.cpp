// [dcl.init.aggr]. Spell the final values in declaration order.
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"

int submit(int n) {
    Range local{-7, n, 0, 53};
    Range literal{0, n, -19, 0};
    return inspect_ranges(&local, &literal);
}
}
