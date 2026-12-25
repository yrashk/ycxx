#include "sample.h"

int local(int value) {
    struct Sample x;
    x.delta = value;
    x.key = value;
    return x.delta + x.key;
}

int replace(struct Sample *p, int value, unsigned int key) {
    p->delta = value;
    p->key = key;
    return 0;
}

int advance(struct Sample *p, int i, int value) {
    p[i].delta = value;
    p[i++].key = value;
    return i;
}
