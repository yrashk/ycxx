// [dcl.init.aggr]. C++ requires a direct member designator.
// FLAGS: -pedantic-errors
#include "api.h"
void bad() {
    Packet packet = {.part.base = 11};
}
//! error[ycxx]@5:27
//! error[ycxx]@5:38
//! error[gcc]@5:22
//! error[clang]@5:22
