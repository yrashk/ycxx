// [expr.sub], [expr.bit.and], [expr.cond], [expr.post.incr] and [basic.scope.block].
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"

void store_masked(short *p, int pos, int n) {
    p[pos & (Capacity - 1)] = static_cast<short>(n);
}

void store_local(short *p, int pos, int n) {
    int Capacity = 4;
    p[pos & (Capacity - 1)] = static_cast<short>(n);
}

void store_selected(short *p, int pos, int enabled) {
    p[enabled ? (pos++ & (Capacity - 1)) : Reserve] = 71;
    p[0] = static_cast<short>(pos);
}
}
