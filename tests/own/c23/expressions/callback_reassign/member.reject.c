// N3096 6.5.16.1. A different callback result type is still incompatible through a field.
// FLAGS: -pedantic-errors
#include "api.h"
struct Wide { long long (*step)(int); };
void bad(Action fn, const struct Wide *p) {
    fn = p->step;
}
//! error[ycxx]@6:13
//! error[gcc]@6:8
//! error[clang]@6:8
