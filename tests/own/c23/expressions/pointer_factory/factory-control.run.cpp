// [expr.static.cast], [dcl.init] and [stmt.return]. Both void pointer conversions need casts.
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"

Sample *explicit_result() {
    Sample *p = static_cast<Sample *>(create(sizeof(Sample)));
    return p;
}

Sample *implicit_result() {
    Sample *p = static_cast<Sample *>(create(sizeof(Sample)));
    return p;
}

Sample *typed_result(int key) {
    Sample *p = lookup(key);
    return p;
}

Sample *explicit_const_slot() {
    Sample *const p = static_cast<Sample *>(create(sizeof(Sample)));
    return p;
}

Sample *implicit_const_slot() {
    Sample *const p = static_cast<Sample *>(create(sizeof(Sample)));
    return p;
}
}
