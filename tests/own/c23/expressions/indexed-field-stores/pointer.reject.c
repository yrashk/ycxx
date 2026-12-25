// N3220 6.5.17.2. An integer pointer cannot supply an enumerated value.
#include "slot.h"
int set(struct Slot *p, int i, int x) {
    p[i].mark = &x;
    return 0;
}
//! error[ycxx]@4:17
//! error[gcc]@4:17
//! error[clang]@4:15
