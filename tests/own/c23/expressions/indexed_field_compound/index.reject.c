// N3096 6.5.2.1p1. The outer index must have integer type.
#include "api.h"
void bad(struct Table *p, int *row) {
    p->grid[row][1] -= 3; //! error:12
}
