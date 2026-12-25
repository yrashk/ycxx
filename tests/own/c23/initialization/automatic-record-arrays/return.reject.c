// N3220 6.8.7.5 and 6.5.17.2. A structure cannot supply an int result.
#include "cell.h"
int bad(void) {
    struct Cell cells[3] = {};
    return *cells;
}
//! error[ycxx]@5:13
//! error[gcc]@5:12
//! error[clang]@5:12
