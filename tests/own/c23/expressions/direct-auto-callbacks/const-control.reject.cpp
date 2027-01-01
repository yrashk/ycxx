// [expr.assign]. Initialization is allowed, reassignment is not.
#include "api.h"
int bad(int n) {
    int (*const op)(int) = increment;
    op = reflect; //! error
    return op(n);
}
