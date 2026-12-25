// N3096 6.7.8p3 and 6.9.1. The original tags give the same two forwarding functions.
// PEER: observer.cpp
#include "formals.h"

int relay_snapshot(const struct SnapshotRecord *const packet, int code) {
    return observe_snapshot(packet, code);
}

int relay_pending(int code, struct Pending *packet) {
    return observe_pending(code, packet);
}
