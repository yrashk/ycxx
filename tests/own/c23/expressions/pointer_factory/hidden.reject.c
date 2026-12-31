// N3096 6.2.1 and 6.5.2.2p1. The parameter hides the function.
#include "api.h"
void bad(int lookup) {
    Sample *p = lookup(37);
}
//! error[ycxx]@4:17
//! error[gcc]@4:17
//! error[clang]@4:23
