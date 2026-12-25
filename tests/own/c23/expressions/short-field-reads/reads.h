#include "sample.h"

int difference(const struct Sample *p) {
    return p->key - p->delta;
}

int negative(const struct Sample *p, int i) {
    int value = p[i].delta;
    return value;
}

int high(const struct Sample *p, int i) {
    unsigned int value = p[i].key;
    return value == 65535U;
}

int wrapped(const struct Sample *p) {
    unsigned int value = p->delta;
    return value == 0xfffffffdU;
}

int below(const struct Sample *p) {
    return p->key - p->delta < 0;
}
