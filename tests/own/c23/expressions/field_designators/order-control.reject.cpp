// [dcl.init.aggr]. C++ designators follow declaration order.
// FLAGS: -pedantic-errors
#include "api.h"
void build(int n) {
    Range local = {.limit = n, .low = 13};
}
//! error[ycxx]@5:32
//! error[gcc]@5:41
//! error[clang]@5:39
