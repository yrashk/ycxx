// N3096 6.5.2.2p2. Only the first call has an empty parameter list.
#include "api.h"
int bad(void) {
    return pick()();
}
//! error[ycxx]@4:19
//! error[gcc]@4:12
//! error[clang]@4:19
