#include "packet.h"

int reset(struct Packet *out) {
    struct Packet empty = {-1, 0};
    *out = empty;
    empty.sequence = 7;
    return empty.sequence;
}

int take(struct Packet *out, const struct Packet *source, int next) {
    *out = source[next++];
    return next;
}
