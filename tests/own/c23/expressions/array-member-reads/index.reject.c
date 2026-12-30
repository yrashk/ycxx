// N3096 6.5.2.1p1. Both operands of the second subscript are pointers.
#include "table.h"

int lookup(const struct Table *t, int *column) {
    return t->codes[1][column]; //! error
}
