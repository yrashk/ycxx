// N3096 6.5.16p2. The tagged enum object is read-only.
#include "api.h"
int bad(void) {
    const enum Phase state = Idle;
    state = Active;
    return 0;
}
//! error[ycxx]@5:5
//! error[gcc]@5:11
//! error[clang]@5:11
