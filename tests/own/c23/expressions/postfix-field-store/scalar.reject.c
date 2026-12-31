// N3096 6.5.3.2p2. The old guard value is an integer.
#include "api.h"
void bad(struct Writer *p, int x) {
    *p->guard++ = x;
}
//! error[ycxx]@5:6
//! error[gcc]@5:5
//! error[clang]@5:5
