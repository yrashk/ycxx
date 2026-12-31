// N3096 6.5.2.2 and 6.5.16.1. A pointer cannot supply the enum argument.
// FLAGS: -pedantic-errors
#include "api.h"
int test(int x, int *Open) {
    if (check(x, Open) != Ready) {
        cleanup(x);
    }
    return finish(x);
}
//! error[ycxx]@5:18
//! error[gcc]@5:18
//! error[clang]@5:18
