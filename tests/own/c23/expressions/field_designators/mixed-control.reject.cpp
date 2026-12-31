// [dcl.init.aggr]. C++ forbids mixing positional and designated clauses.
// FLAGS: -pedantic-errors
#include "api.h"
void build(int n) {
    Range local = {7, .step = n, 23};
}
//! error[ycxx]@5:19
//! error[gcc]@5:23
//! error[clang]@5:23
