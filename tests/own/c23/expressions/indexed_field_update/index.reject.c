// N3096 6.5.2.1p1. A pointer cannot serve as a column index.
#include "api.h"
void bad(struct Board *p, int *col) {
    p->grid[0][col]++; //! error:15
}
