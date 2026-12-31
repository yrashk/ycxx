// N3096 6.2.4, 6.5.2.5, 6.5.3.2 and 6.5.16.1. The objects last until block exit.
// PEER: observer.cpp
// EXIT: 0
#include "api.h"

int initial(int n) {
    struct Counter *p;
    p = &(struct Counter){n};
    return p->value;
}

int advance(int n) {
    struct Counter *p;
    p = &(struct Counter){n};
    p->value = n + 1;
    return p->value;
}

int preserve(int n) {
    struct Counter *p;
    struct Counter *q;
    p = &(struct Counter){n, 31};
    p->value = n + 7;
    q = &(struct Counter){19, -13};
    q->guard = 47;
    return p->value + p->guard;
}
