// [basic.stc.auto], [expr.unary.op] and [expr.ref]. Use named automatic objects.
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"

int initial(int n) {
    Counter first{n, 0};
    Counter *p = &first;
    return p->value;
}

int advance(int n) {
    Counter first{n, 0};
    Counter *p = &first;
    p->value = n + 1;
    return p->value;
}

int preserve(int n) {
    Counter first{n, 31};
    Counter *p = &first;
    p->value = n + 7;
    Counter second{19, -13};
    Counter *q = &second;
    q->guard = 47;
    return p->value + p->guard;
}
}
