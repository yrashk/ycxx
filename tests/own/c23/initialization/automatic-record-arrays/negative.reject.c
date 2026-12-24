// N3220 6.7.7.3. A constant array bound must be positive.
#include "cell.h"
int bad(void) {
    struct Cell cells[-1] = {};
    return 0;
}
//! error[ycxx]@4:23
//! error[gcc]@4:17
//! error[clang]@4:23
