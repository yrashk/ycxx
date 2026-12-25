// [expr.ref] and [expr.ass]. The element retains const.
#include "sample.h"
int invalid(const Sample *p) {
    p[1].key = 1; //! error
    return 0;
}
