// [dcl.array]. The bound must be positive before parameter adjustment.
// FLAGS: -pedantic-errors
#include "api.h"
int bad(int *p) {
    int (*op)(int a[0]) = inc; //! error
    return op(p);
}
