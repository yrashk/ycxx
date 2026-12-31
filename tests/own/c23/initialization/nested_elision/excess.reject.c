// N3096 6.7.10. The fifth scalar would start another array element.
// FLAGS: -pedantic-errors
#include "api.h"
void bad(void) {
    struct Frame rows[1] = {
        3, 5, 7, 11, 13
    };
}
//! error[gcc]@7:5
//! error[ycxx]@6:22
//! error[clang]@6:22
