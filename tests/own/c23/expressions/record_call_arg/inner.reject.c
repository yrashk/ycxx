// N3096 6.5.2.2p2. The second argument of the outer call cannot supply the inner one.
#include "api.h"
int bad(void) {
    return consume_block(make_block(), 7);
}
//! error[ycxx]@4:37
//! error[gcc]@4:26
//! error[clang]@4:37
