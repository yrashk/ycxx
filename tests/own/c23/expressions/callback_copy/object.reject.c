// N3096 6.5.16.1. An object pointer member cannot supply a callback.
// FLAGS: -pedantic-errors
#include "api.h"
struct Data { int *target; };
void bad(struct Receiver *dst, const struct Data *src) {
    dst->target = src->target;
}
//! error[ycxx]@6:24
//! error[gcc]@6:17
//! error[clang]@6:17
