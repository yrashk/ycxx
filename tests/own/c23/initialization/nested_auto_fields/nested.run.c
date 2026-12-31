// N3096 6.2.3, 6.3.1.3 and 6.7.10. A nested designator selects a leaf of the current object.
// PEER: observer.cpp
// EXIT: 0
#include "api.h"

int cross(int n) {
    struct Packet packet = {.part.base = 11, n, 17, 23};
    return inspect(&packet);
}

int patch(int n) {
    struct Packet packet = {
        29, {.count = 37, .base = 31}, 41,
        .part.flags = n
    };
    return inspect(&packet);
}

int replace(int n) {
    struct Packet packet = {
        .prefix = 43, .part = {47, 53, 59},
        .part = {.base = n}, 61
    };
    return inspect(&packet);
}
