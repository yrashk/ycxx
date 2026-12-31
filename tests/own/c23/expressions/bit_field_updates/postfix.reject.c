// N3096 6.5.2.4p1. The operand must be a modifiable lvalue.
#include "api.h"
int bad(const struct Gauge *p) {
    return p->count--;
}
//! error[ycxx]@4:15
//! error[gcc]@4:20
//! error[clang]@4:20
