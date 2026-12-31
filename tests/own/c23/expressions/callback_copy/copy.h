#include "api.h"

void copy_from(struct Receiver *dst, const struct Source *src) {
    dst->target = src->target;
}

void copy_slot(struct Receiver *dst, const struct Receiver *src) {
    dst->target = src->target;
}

int invoke(struct Receiver *p, int n) {
    return p->target(n);
}
