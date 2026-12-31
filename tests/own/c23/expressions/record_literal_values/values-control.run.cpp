// [expr.call], [class.copy.assign] and [dcl.init.aggr].
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"

int submit_change(int n) {
    return accept_change(Change{n, -17});
}

int apply_change(int n) {
    Change local{23, 41};
    local = Change{-7, n};
    return local.delta - local.base;
}
}
