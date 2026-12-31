// N3096 6.5.2.1 and 7.21. A scalar member is not an array.
#include "shelf.h"
enum { Bad = __builtin_offsetof(Rack, marker[0]) };
//! error[ycxx]@3:46
//! error[gcc]@3:45
//! error[clang]@3:47
