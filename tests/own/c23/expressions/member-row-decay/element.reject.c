// N3096 6.3.2.1 and 6.5.16.1. The element itself contributes const.
#include "matrix.h"
int bad(Map *map) {
    int *p;
    p = map->cells[map->active];
    return 0;
}
//! error[ycxx]@5:9
//! error[gcc]@5:7
//! error[clang]@5:7
