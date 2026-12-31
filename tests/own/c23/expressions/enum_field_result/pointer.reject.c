// N3096 6.5.16.1p1. A pointer cannot supply the value of the enum member.
#include "api.h"
int bad(struct Channel *p, int *value) {
    return (p->status = value);
}
//! error[ycxx]@4:25
//! error[gcc]@4:25
//! error[clang]@4:23
