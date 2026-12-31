// N3096 6.3.2.1 and 6.5.16p2. Qualification reaches the element through both indices.
#include "api.h"
void bad(const struct Tile *tile) {
    tile->cells[1][2] = 7; //! error:23
}
