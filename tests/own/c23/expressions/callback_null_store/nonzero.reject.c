// N3096 6.3.2.3p3 and 6.5.16.1p1. An integer constant of value one cannot clear a callback.
// FLAGS: -pedantic-errors
#include "api.h"
void bad(struct Slot *p) {
    p->action = 1;
}
//! error[ycxx]@5:17
//! error[gcc]@5:15
//! error[clang]@5:15
