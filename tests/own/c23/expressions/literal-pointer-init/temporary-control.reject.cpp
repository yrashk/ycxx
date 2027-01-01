// [expr.unary.op]. The C++ aggregate prvalue is not an lvalue.
// FLAGS: -pedantic-errors
#include "api.h"
int bad()
{
    Pair *p = &Pair{3, 5}; //! error
    return 0;
}
