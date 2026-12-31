// N3096 6.5.2.3p1. Only members of the selected record can supply the index.
#include "api.h"
void bad(struct Sample *base, int *counts) {
    struct Sample *view;
    view = select_samples(1, base);
    counts[view[0].missing]++;
}
//! error[ycxx]@6:20
//! error[gcc]@6:19
//! error[clang]@6:20
