// N3096 6.5.2.1p1. A pointer cannot index another pointer.
#include "api.h"
void bad(struct Sample *base, int *counts) {
    struct Sample *view;
    view = select_samples(1, base);
    counts[view[base].bucket]++;
}
//! error[ycxx]@6:17
//! error[gcc]@6:16
//! error[clang]@6:16
