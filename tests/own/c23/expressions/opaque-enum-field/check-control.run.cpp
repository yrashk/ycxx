// [expr.reinterpret.cast], [expr.ref], [expr.eq] and [stmt.if].
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"

int is_ready(Handle *h) {
    if (reinterpret_cast<Channel *>(h->link)->phase == Ready)
        return 31;
    return 37;
}

int still_live(Handle *h) {
    if (Lost != reinterpret_cast<const Channel *>(h->link)->phase)
        return 41;
    return 43;
}
}
