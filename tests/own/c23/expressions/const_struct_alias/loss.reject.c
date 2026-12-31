// N3096 6.5.16.1. A mutable destination would drop the pointee qualifier.
// FLAGS: -pedantic-errors
#include "api.h"
void bad(struct Gauge **slot, Snapshot *source) {
    *slot = source;
}
//! error[ycxx]@5:13
//! error[gcc]@5:11
//! error[clang]@5:11
