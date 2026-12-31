// N3096 6.2.1 and 6.5.2.2p1. The parameter hides the function.
#include "api.h"
unsigned long bad(int obtain) {
    Result r;
    r = obtain(1);
    return 0;
}
//! error[ycxx]@5:9
//! error[gcc]@5:9
//! error[clang]@5:15
