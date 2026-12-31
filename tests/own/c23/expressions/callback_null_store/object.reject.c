// N3096 6.5.16.1p1. An object pointer cannot supply a function pointer.
// FLAGS: -pedantic-errors
#include "api.h"
void bad(struct Slot *p, int *value) {
    p->action = value;
}
//! error[ycxx]@5:17
//! error[gcc]@5:15
//! error[clang]@5:15
