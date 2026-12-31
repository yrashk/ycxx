// N3096 6.5.16. A const pointer slot cannot be overwritten.
#include "api.h"
void bad(Reading *const *slot, Snapshot *source) {
    *slot = source;
}
//! error[ycxx]@4:11
//! error[gcc]@4:11
//! error[clang]@4:11
