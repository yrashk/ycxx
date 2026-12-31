// [dcl.init.aggr]. There are more clauses than aggregate elements.
#include "api.h"
int bad() {
    return Point{1, 2, 3, 4}.x;
}
//! error[ycxx]@4:27
//! error[gcc]@4:28
//! error[clang]@4:27
