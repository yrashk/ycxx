// N3096 6.2.1 and 6.7.10. The parameter hides the function of the same name.
// FLAGS: -pedantic-errors
#include "api.h"
int bad(int *adjust) {
    Action const fn = adjust;
    return fn(1);
}
//! error[ycxx]@5:23
//! error[gcc]@5:23
//! error[clang]@5:18
