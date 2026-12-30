// N3096 6.5.2.3p3 and 6.5.2.4p1. The selected record is const.
#include "api.h"
int bad(const struct Meter *base) {
    const struct Meter *view = base;
    return view[0].level++;
}
//! error[ycxx]@5:20
//! error[gcc]@5:25
//! error[clang]@5:25
