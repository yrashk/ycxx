// N3096 6.3.2.3p7, 6.5.2.2 and 6.5.4. Recover the original Packet for each result type.
// PEER: observer.cpp
// EXIT: 0
#include "api.h"

void update(struct Envelope *p) {
    touch((Packet *)p->context);
}

unsigned long widen(struct Envelope *p) {
    unsigned long result;
    result = code((Packet *)p->context);
    return result;
}

unsigned long measure(struct Envelope *p) {
    return extent((const Packet *)p->context);
}

int *next_packet(struct Envelope *p) {
    return successor((Packet *)p->context);
}
