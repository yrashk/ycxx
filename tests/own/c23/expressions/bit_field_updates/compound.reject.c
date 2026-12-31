// N3096 6.5.16p2. A const receiver makes its bit-fields read-only.
#include "api.h"
void bad(const struct Gauge *p) {
    p->count += 1;
}
//! error[ycxx]@4:8
//! error[gcc]@4:14
//! error[clang]@4:14
