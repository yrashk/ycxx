// N3096 6.7.2.1p20, 6.7.10. There is no third fixed field.
// FLAGS: -pedantic-errors
#include "report.h"
struct Report bad = {3, 5, 7};
//! error[ycxx]@4:28
//! error[gcc]@4:21
//! error[clang]@4:28
