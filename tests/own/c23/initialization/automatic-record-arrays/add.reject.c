// N3220 6.5.7. Dereferencing the decayed pointer yields a structure.
#include "cell.h"
int bad(void) {
    struct Cell cells[3] = {};
    return *cells + 1;
}
//! error[ycxx]@5:13
//! error[gcc]@5:19
//! error[clang]@5:19
