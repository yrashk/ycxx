// N3096 6.5.6. A function address cannot be offset to find another callback.
// FLAGS: -pedantic-errors
#include "api.h"
Hook slots[2] = {0, imported + 1};
//! error[ycxx]@4:21
//! error[gcc]@4:30
//! error[clang]@4:30
