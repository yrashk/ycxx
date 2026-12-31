// N3096 6.3.2.3, 6.5.4 and 6.7.10.
// PEER: observer.cpp
// EXIT: 0
#include "api.h"

struct Cell *recover(void *ctx) {
    struct Cell *p = (struct Cell *)ctx;
    return p;
}

Cell *replace(void *ctx, int value) {
    Cell *p = (Cell *)ctx;
    p->value = value;
    return p;
}

const Cell *view(const void *ctx) {
    const Cell *p = (const Cell *)ctx;
    return p;
}
