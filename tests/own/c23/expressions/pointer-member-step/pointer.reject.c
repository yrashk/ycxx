// N3096 6.5.16.2p1. The displacement must be an integer.
#include "api.h"
void bad(struct Cursor *p, int *distance) {
    p->target += distance;
}
//! error[ycxx]@4:15
//! error[gcc]@4:15
//! error[clang]@4:15
