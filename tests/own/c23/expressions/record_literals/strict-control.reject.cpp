// [expr.cast] and [expr.type.conv]. A C compound literal requires an extension.
// FLAGS: -pedantic-errors
#include "api.h"
int bad() {
    return (struct Pair){}.last;
}
//! error[ycxx]@5:13
//! error[ycxx]@5:24
//! error[ycxx]@5:27
//! error[gcc]@5:26
//! error[clang]@5:12
