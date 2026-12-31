// [expr.reinterpret.cast], [expr.ref] and [stmt.if].
// PEER: observer.cpp
// EXIT: 0
extern "C" {
#include "api.h"

int poll_device(Device *p) {
    Control *local;
    local = reinterpret_cast<Control *>(p->state);
    if (local->enabled) {
        notify(31);
    }
    return 47;
}
}
