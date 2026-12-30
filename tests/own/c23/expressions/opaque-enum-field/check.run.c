// N3096 6.3.1.1, 6.3.2.3p7, 6.5p7, 6.5.2.3, 6.5.4, 6.5.9 and 6.8.4.1.
// PEER: observer.cpp
// EXIT: 0
#include "api.h"

int is_ready(struct Handle *h) {
    if (((Channel *)h->link)->phase == Ready)
        return 31;
    return 37;
}

int still_live(struct Handle *h) {
    if (Lost != ((const Channel *)h->link)->phase)
        return 41;
    return 43;
}
