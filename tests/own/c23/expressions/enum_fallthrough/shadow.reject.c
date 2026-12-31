// N3096 6.2.1 and 6.5.9. The parameter hides the enumerator.
// FLAGS: -pedantic-errors
#include "api.h"
int test(int x, int *Ready) {
    if (check(x, Open) != Ready) {
        cleanup(x);
    }
    return finish(x);
}
//! error[ycxx]@5:27
//! error[gcc]@5:24
//! error[clang]@5:24
