// N3220 6.5.3.4 and 6.5.17.1. The receiver makes the selected member read-only.
#include "machine.h"
int bad(const struct Machine *m) {
    m->total += 1;
    return 0;
}
//! error[ycxx]@4:8
//! error[gcc]@4:14
//! error[clang]@4:14
