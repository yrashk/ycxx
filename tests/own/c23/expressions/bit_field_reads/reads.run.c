// N3096 6.3.1.1, 6.3.1.8, 6.5.2.3 and 6.7.2.1.
// PEER: observer.cpp
// EXIT: 0
#include "api.h"

int signed_read(const struct Meter *p) {
    return p->delta;
}

int narrow_math(const struct Meter *p) {
    return (p->code - 8) / 2;
}

int wide_math(const struct Meter *p) {
    return (p->whole - 8) / 2;
}

int local_read(void) {
    struct Meter m;
    fill(&m);
    return m.delta + m.check;
}
