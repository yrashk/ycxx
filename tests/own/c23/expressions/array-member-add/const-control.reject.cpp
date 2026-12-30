// [expr.ref], [expr.sub] and [expr.assign].
#include "block.h"
int bad(const Block *p, int i) {
    p->lane[i] += 3; //! error
    return 0;
}
