// N3096 6.5.16.2p1. An arithmetic left operand requires an arithmetic right operand.
#include "block.h"
int bad(int *delta) {
    struct Block b = {};
    b.lane[1] += delta;
    return 0;
}
//! error[gcc]@5:15
//! error[clang]@5:15
//! error[ycxx]@5:18
