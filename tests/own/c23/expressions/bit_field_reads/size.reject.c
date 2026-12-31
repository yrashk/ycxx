// N3096 6.5.3.4p1. Even a full-width field is a bit-field.
#include "api.h"
unsigned long bad(const struct Meter *p) {
    return sizeof(p->whole);
}
//! error[ycxx]@4:22
//! error[gcc]@4:18
//! error[clang]@4:18
