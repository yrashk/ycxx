// N3096 6.2.1 and 6.5.2.1p1. The inner scalar hides the assigned pointer.
#include "api.h"
void bad(struct Sample *base, int *counts) {
    struct Sample *view;
    view = select_samples(1, base);
    {
        int view = 2;
        counts[view[0].bucket]++;
    }
}
//! error[ycxx]@8:20
//! error[gcc]@8:20
//! error[clang]@8:20
