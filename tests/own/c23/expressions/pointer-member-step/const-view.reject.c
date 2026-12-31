// N3096 6.5.2.3p4 and 6.5.16p2. The enclosing const reaches the pointer.
#include "api.h"
void bad(const struct Cursor *p, int n) {
    p->target -= n;
}
//! error[ycxx]@4:8
//! error[gcc]@4:15
//! error[clang]@4:15
