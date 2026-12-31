// N3096 6.3.2.3p1, 6.5.2.2, 6.5.4, 6.5.16.1 and 6.7.10p12.
// PEER: observer.cpp
// EXIT: 0
#include "api.h"

Sample *explicit_result(void) {
    Sample *p = (Sample *)create(sizeof(Sample));
    return p;
}

Sample *implicit_result(void) {
    Sample *p = create(sizeof(Sample));
    return p;
}

Sample *typed_result(int key) {
    Sample *p = lookup(key);
    return p;
}

Sample *explicit_const_slot(void) {
    Sample *const p = (Sample *)create(sizeof(Sample));
    return p;
}

Sample *implicit_const_slot(void) {
    Sample *const p = create(sizeof(Sample));
    return p;
}
