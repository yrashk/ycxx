// N3220 6.5.3.4 and 6.5.17.1. The element retains const.
#include "sample.h"
int invalid(const struct Sample *p) {
    p[1].key = 1;
    return 0;
}
//! error[ycxx]@4:10
//! error[gcc]@4:14
//! error[clang]@4:14
