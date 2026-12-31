// N3096 6.2.1 and 6.5.2.2. The inner cb is an int, not a function pointer.
#include "api.h"
int bad(Check cb, int n) {
    if (!cb) return 0;
    {
        int cb = 1;
        if (!cb || cb(n)) return 1;
    }
    return 2;
}
//! error[ycxx]@7:20
//! error[gcc]@7:20
//! error[clang]@7:22
