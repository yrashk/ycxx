// N3096 6.5.16.2p1. The arithmetic element requires an arithmetic addend.
#include "api.h"
void bad(struct Tile *tile, int *delta) {
    tile->cells[0][1] += delta;
}
//! error[ycxx]@4:26
//! error[gcc]@4:23
//! error[clang]@4:23
