// N3096 6.5.16.1p1. A pointer cannot supply the integer element value.
#include "row.h"
int bad(struct Row *p, int *x) {
    p->values[1] = x;
    return 0;
}
//! error[gcc]@4:18
//! error[clang]@4:18
//! error[ycxx]@4:20
