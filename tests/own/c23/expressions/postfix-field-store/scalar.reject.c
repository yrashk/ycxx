// N3096 6.5.3.2p2. The old guard value is an integer.
#include "api.h"
void bad(struct Writer *p, int x) {
    *p->guard++ = x;
}
//! error[ycxx]@4:6
//! error[gcc]@4:5
//! error[clang]@4:5
