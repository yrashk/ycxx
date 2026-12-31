// N3096 6.3.1.3, 6.5.2.5 and 6.7.10. Unnamed padding takes no initializer.
// PEER: observer.cpp
// EXIT: 0
#include "api.h"

int submit(unsigned int n, int d) {
    struct Reading positional = {n, d, 113, -47};
    struct Reading empty = {};
    struct Reading designated = {.end = 73, .scale = 19, .delta = d, n};
    return observe(&positional, &empty, &designated,
                   &(struct Reading){.delta = 7, .code = n, .delta = -31, .scale = 89});
}
