// [expr.eq]. The two function pointer types have no composite pointer type.
#include "hooks.h"
int wrong(View hooks) {
    return hooks->start == (Cleanup)0; //! error
}
