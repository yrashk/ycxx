// [expr.static.cast], [dcl.init] and [stmt.return].
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"

struct Cell *recover(void *ctx) {
    struct Cell *p = static_cast<struct Cell *>(ctx);
    return p;
}

Cell *replace(void *ctx, int value) {
    Cell *p = static_cast<Cell *>(ctx);
    p->value = value;
    return p;
}

const Cell *view(const void *ctx) {
    const Cell *p = static_cast<const Cell *>(ctx);
    return p;
}
}
