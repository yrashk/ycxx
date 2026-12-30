// N3096 6.3.2.1, 6.7.3 and 6.5.16.1. Array conversion preserves element const.
// FLAGS: -pedantic-errors
#include "api.h"
int read(void) {
    const struct Pair rows[2] = {};
    struct Pair *p = rows; //! error
    return p->left;
}
