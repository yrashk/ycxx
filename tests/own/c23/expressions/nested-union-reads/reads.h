#include "packet.h"

int scalar(const struct Packet *p) {
    return p->data.delta;
}

int nested(const struct Packet *p) {
    return p->data.span.delta;
}

int origin(const struct Packet *p) {
    return p->data.span.base;
}
