// [basic.stc.auto], [dcl.init.aggr] and [stmt.goto]. Keep storage across the jump.
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"

int read_last(void) {
    return Pair{}.last;
}

int descend(void) {
    Pair left{};
    Pair right{};
    return inspect(&left, &right);
}

int revisit(int n) {
    Pair value{};
again:
    value = Pair{};
    mark(&value);
    n = n - 1;
    if (n > 0) goto again;
    return n;
}
}
