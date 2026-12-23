// N3096 6.7.2.1, 6.7.8 and 6.5.16.1. Both fields have the same callback type.
// PEER: observer.cpp
// EXIT: 0
#include "slots.h"
#include "variant.h"

int install(struct Slots *p) {
    if (!p) return -1;
    if (!p->first) p->first = SELECTED;
    return 0;
}

int invoke_spare(const struct Slots *p, int value) {
    if (!p || !p->spare) return -2;
    return p->spare(value);
}
