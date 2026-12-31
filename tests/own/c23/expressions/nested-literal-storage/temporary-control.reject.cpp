// [expr.unary.op]. A braced statement does not make a prvalue addressable.
// FLAGS: -pedantic-errors
#include "api.h"
int bad(int n)
{
    if (n) {
        Pair *p = &Pair{n, 3}; //! error
        return p->x;
    }
    return 0;
}
