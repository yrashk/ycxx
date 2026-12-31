// N3096 6.5.16.1. Identical fields do not make the pointer targets compatible.
// FLAGS: -pedantic-errors
#include "api.h"
struct Other { int value; int guard; };
int bad(int n) {
    struct Counter *p;
    p = &(struct Other){n};
    return p->value;
}
//! error[ycxx]@7:9
//! error[gcc]@7:7
//! error[clang]@7:7
