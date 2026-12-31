// N3096 6.5.16p2. The receiver makes the member read-only.
#include "api.h"
int bad(const struct Channel *p) {
    return (p->status = Ready);
}
//! error[ycxx]@4:23
//! error[gcc]@4:23
//! error[clang]@4:23
