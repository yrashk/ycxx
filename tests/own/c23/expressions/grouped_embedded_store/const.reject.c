// N3096 6.5.2.3p4 and 6.5.16p2. Taking the address preserves const.
#include "api.h"
void bad(const struct Pair *p) {
    (&p->first)->value = 3;
}
//! error[ycxx]@4:18
//! error[gcc]@4:24
//! error[clang]@4:24
