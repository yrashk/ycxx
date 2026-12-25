// [expr.ref] and [expr.ass]. The indexed element retains const.
#include "slot.h"
int lock(const Slot *p, int i) {
    p[i].mark = Taken; //! error
    return 0;
}
