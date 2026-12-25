// N3220 6.3.2.1, 6.5.3.4 and 6.5.17.1. The indexed element retains const.
#include "slot.h"
int lock(const struct Slot *p, int i) {
    p[i].mark = Taken;
    return 0;
}
//! error[ycxx]@4:10
//! error[gcc]@4:15
//! error[clang]@4:15
