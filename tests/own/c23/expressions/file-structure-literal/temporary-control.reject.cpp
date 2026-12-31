// [expr.unary.op]. The C++ prvalue is not an lvalue.
// FLAGS: -pedantic-errors
#include "api.h"
Reading *bad = &Reading{7, -13, 19}; //! error
