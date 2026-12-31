#include "api.h"

int put(const struct Output *p, int i, int value) {
    p->bytes[i++] = (unsigned char)value;
    p->words[i++] = value;
    return i;
}

int combine(struct Output *p, int i, int delta) {
    p->bytes[i++] += delta;
    p->words[i++] -= delta;
    p->bytes[i++] ^= delta;
    return i;
}
