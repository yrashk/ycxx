// N3096 6.2.1 and 6.5.2.2p1. The newly declared object hides the function.
#include "api.h"
int bad(int input) {
    Reply fetch = fetch(input);
    return 0;
}
//! error[ycxx]@4:19
//! error[gcc]@4:19
//! error[clang]@4:24
