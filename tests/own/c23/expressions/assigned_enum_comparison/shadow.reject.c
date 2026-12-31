// N3096 6.2.1 and 6.5.9. The parameter hides the zero enumerator.
// FLAGS: -pedantic-errors
#include "api.h"
int test(int x, int *Good) {
    int ok;
    ok = (run(x) == Good);
    return ok;
}
//! error[ycxx]@6:21
//! error[gcc]@6:18
//! error[clang]@6:18
