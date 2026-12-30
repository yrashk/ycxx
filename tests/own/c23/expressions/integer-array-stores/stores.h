#include "api.h"

int extract(struct Header *r, int counter, unsigned long bits) {
    r->raw[counter] = bits & 31UL;
    return 0;
}

int bump(struct Header *r, int i, int amount) {
    r->raw[i++] += amount;
    return i;
}

int replace(struct Counters *p, int i, int value, unsigned long wide) {
    p->delta[i] = value;
    p->total[i] = wide;
    p->active[i++] = wide;
    return i;
}

int advance(struct Counters *p, int i, int amount, unsigned long wide) {
    p->delta[i] += amount;
    p->total[i++] += wide;
    return i;
}
