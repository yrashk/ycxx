// N3220 6.8.5.2. The first element has nonscalar type.
#include "cell.h"
int bad(void) {
    struct Cell cells[3] = {};
    if (*cells) return 1;
    return 0;
}
//! error[ycxx]@5:10
//! error[gcc]@5:9
//! error[clang]@5:5
