// [expr.ref], [expr.unary.op], [expr.reinterpret.cast] and [stmt.if].
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"

int read_value(const Panel *p) {
    return (&p->inner)->value;
}

int active(Handle *h) {
    Panel *local;
    local = reinterpret_cast<Panel *>(h->data);
    int result = 17;
    if ((&local->inner)->value) {
        result = 31;
    }
    return result;
}
}
