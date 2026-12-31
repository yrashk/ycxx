// N3096 6.5.2.3p4 and 6.5.16p2. The receiver is const.
#include "api.h"
void bad(const struct Sample *p, int n) {
    p->bits = n;
}
//! error[ycxx]@4:8
//! error[gcc]@4:13
//! error[clang]@4:13
