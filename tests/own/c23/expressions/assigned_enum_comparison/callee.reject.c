// N3096 6.2.1 and 6.5.2.2. The parameter hides the provider.
#include "api.h"
int test(int x, int run) {
    int ok;
    ok = (run(x) != Good);
    return ok;
}
//! error[ycxx]@5:11
//! error[gcc]@5:11
//! error[clang]@5:14
