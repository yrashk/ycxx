// N3096 6.5.2.2 and 6.5.16.1. Equal member lists do not make different tags compatible.
// FLAGS: -pedantic-errors
#include "api.h"
struct Other { int first; int last; };
int bad(void) {
    return inspect(&(struct Pair){}, &(struct Other){});
}
//! error[ycxx]@6:38
//! error[gcc]@6:38
//! error[clang]@6:38
