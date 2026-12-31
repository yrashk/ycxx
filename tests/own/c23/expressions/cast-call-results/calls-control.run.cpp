// [expr.reinterpret.cast], [expr.call] and [conv.integral].
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"

void update(Envelope *p) {
    touch(reinterpret_cast<Packet *>(p->context));
}

unsigned long widen(Envelope *p) {
    unsigned long result;
    result = code(reinterpret_cast<Packet *>(p->context));
    return result;
}

unsigned long measure(Envelope *p) {
    return extent(reinterpret_cast<const Packet *>(p->context));
}

int *next_packet(Envelope *p) {
    return successor(reinterpret_cast<Packet *>(p->context));
}
}
