// [expr.cast] and [expr.type.conv]. A typedef does not enable C literal syntax.
// FLAGS: -pedantic-errors
#include "api.h"
int bad() {
    return (Limit){1, 2}.value;
}
//! error[ycxx]@5:13
//! error[ycxx]@5:19
//! error[gcc]@5:24
//! error[clang]@5:12
