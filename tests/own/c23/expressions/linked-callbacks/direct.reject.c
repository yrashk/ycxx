// N3096 6.5.2.2. A linked callback keeps its prototype.
#include "api.h"
int bad(void) {
    return active();
}
//! error[ycxx]@4:19
//! error[gcc]@4:12
//! error[clang]@4:19
