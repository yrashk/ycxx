// N3096 6.5.2.3p1. The member name must belong to the indexed record.
#include "api.h"
int bad(struct Meter *base) {
    return ++base[0].absent;
}
//! error[ycxx]@4:22
//! error[gcc]@4:21
//! error[clang]@4:22
