// N3096 6.5.3.2p1. Parentheses preserve the bit-field designation.
#include "api.h"
int *bad(struct Meter *p) {
    return &(p->delta);
}
//! error[ycxx]@4:17
//! error[gcc]@4:12
//! error[clang]@4:12
