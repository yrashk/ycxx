// N3096 6.2.1 and 6.5.2.2. The parameter hides the provider even on a skipped path.
#include "api.h"
int test(int x, int run) {
    int ok = 0;
    ok = ok && (run(x) == Good);
    return ok;
}
//! error[ycxx]@5:17
//! error[gcc]@5:17
//! error[clang]@5:20
