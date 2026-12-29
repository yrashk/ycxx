// N3096 6.5.2.1p1. A pointer cannot index an array.
#include "block.h"
int bad(struct Block *p, int *i) {
    p->lane[i] += 3; //! error:12
    return 0;
}
