// N3096 6.5.2.2p2. An indirect aggregate result does not replace a missing argument.
#include "api.h"
int bad(void) {
    struct Block value = make_block();
    return value.lane[0];
}
//! error[ycxx]@4:37
//! error[gcc]@4:26
//! error[clang]@4:37
