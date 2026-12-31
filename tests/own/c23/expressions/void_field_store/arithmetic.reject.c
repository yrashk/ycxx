// N3096 6.5.6 and 6.5.16.2p1. A void pointer lacks a complete element type.
// FLAGS: -pedantic-errors
#include "api.h"
void bad(struct Slots *p, int n) {
    p->target += n;
}
//! error[ycxx]@5:15
//! error[gcc]@5:15
//! error[clang]@5:15
