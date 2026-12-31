// N3096 6.5.2.3p2. The address designates an integer.
#include "api.h"
void bad(struct Pair *p) {
    (&p->prefix)->value = 7;
}
//! error[ycxx]@4:5
//! error[gcc]@4:17
//! error[clang]@4:17
