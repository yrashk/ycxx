// N3096 6.3.2.1, 6.3.2.3p7, 6.5.1, 6.5.2.3 and 6.5.3.2.
// PEER: observer.cpp
// EXIT: 0
#include "api.h"

int read_value(const struct Panel *p) {
    return (&p->inner)->value;
}

int active(struct Handle *h) {
    Panel *local;
    local = (Panel *)h->data;
    int result = 17;
    if ((&local->inner)->value) {
        result = 31;
    }
    return result;
}
