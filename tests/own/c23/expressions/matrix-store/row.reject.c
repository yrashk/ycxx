// N3096 6.5.2.1p1. The outer subscript requires an integer.
#include "api.h"
void bad(struct Tile *tile, int *row) {
    tile->cells[row][0] = 11; //! error:16
}
