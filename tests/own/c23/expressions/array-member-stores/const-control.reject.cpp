// [expr.ref], [expr.sub] and [expr.ass].
#include "row.h"
int bad(const Row *p) {
    p->values[1] = 7; //! error
    return 0;
}
