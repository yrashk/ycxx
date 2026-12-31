// N3096 7.21. The member must belong to the designated type.
#include "api.h"
enum { Missing = __builtin_offsetof(Frame, ticks) };
//! error[ycxx]@3:44
//! error[gcc]@3:18
//! error[clang]@3:18
