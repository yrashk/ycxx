// [conv.qual] and [expr.ass]. The receiver contributes const.
#include "matrix.h"
int bad(const Board *board) {
    short *p;
    p = board->cells[board->active]; //! error
    return 0;
}
