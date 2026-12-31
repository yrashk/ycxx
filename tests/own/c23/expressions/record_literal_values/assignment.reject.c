// N3096 6.5.16.1. A whole-record assignment requires compatible types.
#include "api.h"
struct Other { int base; int delta; };
void bad(void) {
    struct Change local = {3, 7};
    local = (struct Other){5, 8};
}
//! error[ycxx]@6:13
//! error[gcc]@6:13
//! error[clang]@6:11
