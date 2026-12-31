// N3096 6.5.2.1 and 7.21. The array subscript must have integer type.
#include "shelf.h"
enum { Bad = __builtin_offsetof(Rack, weights[1][(int *)0]) };
//! error[ycxx]@3:50
//! error[gcc]@3:49
//! error[clang]@3:50
