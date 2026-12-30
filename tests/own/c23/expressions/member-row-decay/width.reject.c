// N3096 6.5.16.1. Row conversion cannot widen short elements.
#include "matrix.h"
int bad(struct Board *board) {
    int *p;
    p = board->cells[board->active];
    return 0;
}
//! error[ycxx]@5:9
//! error[gcc]@5:7
//! error[clang]@5:7
