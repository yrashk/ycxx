// N3096 6.2.4, 6.5.2.3, 6.5.2.5 and 6.7.10. Empty initialization applies to every field.
// PEER: observer.cpp
// EXIT: 0
#include "api.h"

int read_last(void) {
    return (struct Pair){}.last;
}

int descend(void) {
    return inspect(&(struct Pair){}, &(struct Pair){});
}

int revisit(int n) {
again:
    mark(&(struct Pair){});
    n = n - 1;
    if (n > 0) goto again;
    return n;
}
