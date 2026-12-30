#include "api.h"

int advance(struct Counters *p) {
    unsigned int old = p->type--;
    if (old != 0U || p->type != 0xffffffffU) return 1;
    int byte = p->byte++;
    if (byte != 255 || p->byte != 0) return 2;
    int small = ++p->small;
    if (small != 0 || p->small != 0) return 3;
    int delta = --p->delta;
    if (delta != -301 || p->delta != -301) return 4;
    unsigned long wide = ++p->wide;
    return wide != 0x100000000UL || p->wide != wide;
}

int local(void) {
    struct Counters c = {};
    if (--c.byte != 255 || c.byte != 255) return 1;
    if (c.small-- != 0 || c.small != 65535) return 2;
    c.type--;
    if (++c.type != 0U) return 3;
    return c.type != 0U;
}
