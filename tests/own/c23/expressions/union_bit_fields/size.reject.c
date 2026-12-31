// N3096 6.5.3.4p1. The union has a size but its bit-field cannot be measured.
#include "api.h"
unsigned long bad(const union Compact *p) {
    return sizeof(p->delta);
}
//! error[ycxx]@4:22
//! error[gcc]@4:18
//! error[clang]@4:18
