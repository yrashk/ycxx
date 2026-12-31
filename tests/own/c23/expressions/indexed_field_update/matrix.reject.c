// N3096 6.5.3.1p1. The matrix elements inherit const.
#include "api.h"
int bad(const struct Board *p) {
    return --p->grid[0][1]; //! error:12
}
