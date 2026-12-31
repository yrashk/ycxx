// N3096 6.5.16. The assignment destination must be a modifiable lvalue.
#include "api.h"
void bad(void) {
    const struct Change local = {3, 7};
    local = (struct Change){5, 8};
}
//! error[ycxx]@5:11
//! error[gcc]@5:11
//! error[clang]@5:11
