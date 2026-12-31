// N3096 6.2.1 and 6.5.2.3p2. The inner integer hides the assigned pointer.
#include "api.h"
int bad(int key) {
    struct Unit *target;
    target = select_unit(key);
    {
        int target = 5;
        target->serial = 11;
    }
    return 0;
}
//! error[ycxx]@8:9
//! error[gcc]@8:15
//! error[clang]@8:17
