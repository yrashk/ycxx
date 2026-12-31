// [dcl.array], [dcl.init.aggr] and [basic.stc.static]. Spell the final array elements in order.
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"

int automatic_rows(int n) {
    Entry fixed[4] = {{}, {n, 0}, {13, 17}, {}};
    Entry inferred[] = {{31, 0}, {}, {}, {19, n}, {23, 29}};
    return inspect(fixed, sizeof fixed, inferred, sizeof inferred);
}

int static_rows(void) {
    static Entry fixed[4] = {{}, {37, 0}, {13, 17}, {}};
    static Entry inferred[] = {{31, 0}, {}, {}, {19, 37}, {23, 0}};
    return inspect(fixed, sizeof fixed, inferred, sizeof inferred);
}
}
