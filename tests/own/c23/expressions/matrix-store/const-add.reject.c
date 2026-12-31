// N3096 6.5.2.3p4 and 6.5.16p2. Compound assignment needs a writable element.
#include "api.h"
void bad(const struct Tile *tile) {
    tile->cells[1][2] += 7; //! error:23
}
