// N3096 6.3.2.3 and 6.5.16.1. A function pointer does not point to an object.
// FLAGS: -pedantic-errors
#include "api.h"
typedef int (*Callback)(int);
void bad(struct Slots *p, Callback cb) {
    p->target = cb;
}
//! error[ycxx]@6:17
//! error[gcc]@6:15
//! error[clang]@6:15
