// N3220 6.7.3.3 and 6.7.11. The first union member receives the scalar initializer.
// PEER: observer.cpp
// EXIT: 0
#include "lists.h"

int cleared(void) {
    struct Packet p = {7, {}, {}};
    return inspect(&p, 3);
}
