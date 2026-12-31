// N3096 6.5.16.1. The destination cannot discard pointee const.
#include "api.h"
void bad(struct Slots *p, const void *value) {
    p->target = value;
}
//! error[ycxx]@4:17
//! error[gcc]@4:15
//! error[clang]@4:15
