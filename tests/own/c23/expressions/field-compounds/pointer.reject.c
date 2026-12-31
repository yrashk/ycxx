// N3096 6.5.16.2p1. An arithmetic destination needs an arithmetic operand.
#include "api.h"
void bad(struct Values *p, int *value) {
    p->small += value;
//! error[ycxx]@4:17
//! error[gcc]@4:14
//! error[clang]@4:14
}
