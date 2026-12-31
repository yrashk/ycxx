// N3096 6.2.1 and 6.5.9. The parameter hides the enumerator.
// FLAGS: -pedantic-errors
#include "api.h"
int test(int x, int *Good) {
    int ok = 1;
    ok = ok || (run(x) == Good);
    return ok;
}
//! error[ycxx]@6:27
//! error[gcc]@6:24
//! error[clang]@6:24
