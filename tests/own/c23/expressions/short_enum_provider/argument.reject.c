// N3096 6.5.2.2 and 6.5.16.1. A pointer cannot supply an enum argument.
// FLAGS: -pedantic-errors
#include "api.h"
int test(int x, int *Fast) {
    int ok = 0;
    ok = ok && (choose(x, Fast) != Bad);
    return ok;
}
//! error[ycxx]@6:27
//! error[gcc]@6:27
//! error[clang]@6:27
