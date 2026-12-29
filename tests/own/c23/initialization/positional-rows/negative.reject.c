// N3220 6.7.7.3. A nonempty list cannot repair a negative bound.
#include "row.h"
int bad(void) {
    struct Row rows[-1] = {{1, 2}};
    return 0;
}
//! error[ycxx]@4:21
//! error[gcc]@4:16
//! error[clang]@4:21
