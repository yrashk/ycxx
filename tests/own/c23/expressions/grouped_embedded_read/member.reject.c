// N3096 6.5.2.3p2. The enclosing record owns before.
#include "api.h"
int bad(struct Panel *p) {
    return (&p->inner)->before;
}
//! error[ycxx]@4:25
//! error[gcc]@4:23
//! error[clang]@4:25
