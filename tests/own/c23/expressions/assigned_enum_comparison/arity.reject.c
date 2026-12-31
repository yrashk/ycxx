// N3096 6.5.2.2. The provider needs one argument.
#include "api.h"
int test(void) {
    int ok;
    ok = (run() == Good);
    return ok;
}
//! error[ycxx]@5:15
//! error[gcc]@5:11
//! error[clang]@5:15
