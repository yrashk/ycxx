// N3096 6.5.16p3 and 6.5.3.2p1. The result of assignment is not an lvalue in C.
#include "api.h"
void bad(struct Channel *p) {
    (void)&(p->status = Ready);
}
//! error[ycxx]@4:12
//! error[gcc]@4:11
//! error[clang]@4:11
