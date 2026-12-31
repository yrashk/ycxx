// N3096 6.3.2.1 and 6.5.16p2. An exact result type cannot make the destination writable.
#include "api.h"
int bad(int code) {
    const Stage result = Idle;
    result = sample_phase(code);
    return 0;
}
//! error[ycxx]@5:5
//! error[gcc]@5:12
//! error[clang]@5:12
