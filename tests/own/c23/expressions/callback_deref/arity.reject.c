// N3096 6.5.2.2p2. Indirection retains the one-argument prototype.
#include "api.h"
int bad(Test cb) {
    return (*cb)();
}
//! error[ycxx]@4:18
//! error[gcc]@4:13
//! error[clang]@4:18
