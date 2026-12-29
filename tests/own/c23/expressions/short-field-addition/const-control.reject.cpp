// [expr.ref] and [expr.ass]. The indexed destination retains const.
#include "row.h"
int invalid(const Row *p) {
    p[1].key += p[0].key; //! error
    return 0;
}
