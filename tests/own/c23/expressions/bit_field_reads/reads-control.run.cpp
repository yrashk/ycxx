// [class.bit], [expr.ref], [conv.prom] and [expr.arith.conv].
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"

int signed_read(const Meter *p) {
    return p->delta;
}

int narrow_math(const Meter *p) {
    return (p->code - 8) / 2;
}

int wide_math(const Meter *p) {
    return (p->whole - 8) / 2;
}

int local_read() {
    Meter m;
    fill(&m);
    return m.delta + m.check;
}
}
