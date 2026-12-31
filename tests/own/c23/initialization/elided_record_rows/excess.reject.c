// N3096 6.7.10. Continuing after the last field would exceed the outer bound.
// FLAGS: -pedantic-errors
#include "api.h"
void bad(void) {
    static struct Span rows[2] = {
        [1].high = 7, 11, 13
    };
}
//! error[gcc]@7:5
//! error[ycxx]@6:27
//! error[clang]@6:27
