// N3220 6.7.11. Empty initialization cannot determine the bound.
// FLAGS: -pedantic-errors
#include "cell.h"
int bad(void) {
    struct Cell cells[] = {};
    return 0;
}
//! error[ycxx]@5:23
//! error[gcc]@5:17
//! error[clang]@5:27
