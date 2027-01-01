// N3096 6.7.2.1p20, 6.7.10. No initializer can designate the flexible tail.
// FLAGS: -pedantic-errors
#include "report.h"
struct Report bad = {.id = 3, .data = {5}};
//! error[ycxx]@4:32
//! error[gcc]@4:39
//! error[clang]@4:39
