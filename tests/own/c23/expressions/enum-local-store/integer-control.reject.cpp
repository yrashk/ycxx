// [expr.ass] and [dcl.enum]. An int is not implicitly convertible to Result.
#include "api.h"
int bad(int input) {
    Result state = OK;
    state = input; //! error
    return 0;
}
