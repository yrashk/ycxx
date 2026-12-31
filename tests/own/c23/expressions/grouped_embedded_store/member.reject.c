// N3096 6.5.2.3p2. The enclosing record owns prefix.
#include "api.h"
void bad(struct Pair *p) {
    (&p->first)->prefix = 5;
}
//! error[ycxx]@4:18
//! error[gcc]@4:16
//! error[clang]@4:18
