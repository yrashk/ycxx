#include "packet.h"

static int visits;

int inspect(struct Packet *p, int mode) {
    if (mode != visits % 3) return 1;
    ++visits;
    if (p->before != (mode == 1 ? 17 : mode == 2 ? 53 : 0)) return 2;
    if (p->buffer.stamp != (mode == 1 ? -23 : 0)) return 3;
    if (p->after != (mode == 1 ? 41 : 0)) return 4;
    for (int i = 0; i < 5; ++i) {
        if (p->buffer.bytes[i] != 0) return 5;
        p->buffer.bytes[i] = 255;
    }
    for (int i = 0; i < 3; ++i) {
        if (p->slots[i] != 0) return 6;
        p->slots[i] = -77;
    }
    return 0;
}
