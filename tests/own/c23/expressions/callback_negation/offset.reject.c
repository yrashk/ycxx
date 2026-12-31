// N3096 6.5.6. A function pointer does not point to a complete object type.
// FLAGS: -pedantic-errors
#include "api.h"
int bad(Check cb) {
    if (!(cb + 1)) return 1;
    return 0;
}
//! error[ycxx]@5:11
//! error[gcc]@5:14
//! error[clang]@5:14
