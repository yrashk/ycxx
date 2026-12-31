// N3096 6.5.16. The destination retains const after initialization.
#include "api.h"
void bad(int n) {
    const struct Point p = (struct Point){n, 2};
    p.y = 7;
}
//! error[ycxx]@5:7
//! error[gcc]@5:9
//! error[clang]@5:9
