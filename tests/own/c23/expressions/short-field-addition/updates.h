#include "row.h"

int combine(struct Row *p, int i, int j) {
    p[i++].key += p[j].key;
    return i;
}

int adjust(struct Row *p, int amount, unsigned int mask) {
    p->delta += amount;
    p->key += mask;
    return p->delta;
}

int local(int value) {
    struct Row row;
    row.delta = -6;
    row.key = 1;
    row.delta += value;
    row.key += -2;
    return row.key + row.delta;
}
