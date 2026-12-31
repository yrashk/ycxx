// N3096 6.3.2.1, 6.5.2.2, 6.5.2.5 and 6.5.16.1. Each use takes the full value.
// PEER: observer.cpp
// EXIT: 0
#include "api.h"

int submit_change(int n) {
    return accept_change((struct Change){n, -17});
}

int apply_change(int n) {
    struct Change local = {23, 41};
    local = (struct Change){.delta = n, .base = -7};
    return local.delta - local.base;
}
