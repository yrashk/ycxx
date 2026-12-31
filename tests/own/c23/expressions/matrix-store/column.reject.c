// N3096 6.5.2.1p1. The inner subscript requires an integer.
#include "api.h"
void bad(struct Tile *tile, int *col) {
    tile->cells[1][col] += 13; //! error:19
}
