// N3096 6.2.1, 6.3.1.1, 6.5.2.1, 6.5.2.4, 6.5.10, 6.5.15, 6.5.16.1 and 6.7.2.2.
// PEER: observer.cpp
// EXIT: 0
#include "api.h"

void store_masked(short *p, int pos, int n) {
    p[pos & (Capacity - 1)] = (short)n;
}

void store_local(short *p, int pos, int n) {
    int Capacity = 4;
    p[pos & (Capacity - 1)] = (short)n;
}

void store_selected(short *p, int pos, int enabled) {
    p[enabled ? (pos++ & (Capacity - 1)) : Reserve] = 71;
    p[0] = (short)pos;
}
