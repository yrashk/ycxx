// N3096 6.3.2.1p1 and 6.5.2.4p1. The selected field is const.
#include "api.h"
void bad(struct Sample *base) {
    const struct Sample *view;
    view = select_samples(1, base);
    view[0].bucket++;
}
//! error[ycxx]@6:13
//! error[gcc]@6:19
//! error[clang]@6:19
