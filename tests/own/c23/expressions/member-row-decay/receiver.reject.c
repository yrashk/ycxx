// N3096 6.5.2.3 and 6.5.16.1. The receiver contributes const.
#include "matrix.h"
int bad(const struct Board *board) {
    short *p;
    p = board->cells[board->active];
    return 0;
}
//! error[ycxx]@5:9
//! error[gcc]@5:7
//! error[clang]@5:7
