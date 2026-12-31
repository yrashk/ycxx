// N3096 6.3.2.1, 6.3.2.3p7, 6.5.2.3 and 6.8.4.1.
// PEER: observer.cpp
// EXIT: 0
#include "api.h"

int poll_device(struct Device *p) {
    Control *local;
    local = (Control *)p->state;
    if (local->enabled) {
        notify(31);
    }
    return 47;
}
