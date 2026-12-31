// N3096 6.5.2.2p2. The call still requires an explicit step argument.
#include "api.h"
struct Block bad(struct Block input) {
    return shift_block(input);
}
//! error[ycxx]@4:29
//! error[gcc]@4:12
//! error[clang]@4:29
