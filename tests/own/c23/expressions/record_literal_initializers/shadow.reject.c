// N3096 6.2.1 and 6.5.2.5. The parameter hides the alias in the initializer.
#include "api.h"
int bad(struct Point Coordinate) {
    struct Point p = (Coordinate){1, 2};
    return 0;
}
//! error[ycxx]@4:23
//! error[gcc]@4:34
//! error[clang]@4:34
