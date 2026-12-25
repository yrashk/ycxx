// N3096 6.2.7, 6.3.2.1p2, 6.7.6.3p14 and 6.9.1. Only the pointer's own const drops.
// PEER: observer.cpp
#include "formals.h"

int relay_snapshot(const Snapshot *const packet, int code) {
    return observe_snapshot(packet, code);
}

int relay_pending(int code, Ticket *packet) {
    return observe_pending(code, packet);
}
