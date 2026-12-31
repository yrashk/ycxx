// N3096 6.5.16p2. The enum local must be writable.
#include "api.h"
void *bad(int code) {
    const Result r = Error;
    r = obtain(code);
    return 0;
}
//! error[ycxx]@5:5
//! error[gcc]@5:7
//! error[clang]@5:7
