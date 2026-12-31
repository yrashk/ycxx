// N3096 6.5.2.3p2. The inner record has no serial member.
#include "api.h"
int bad(int key) {
    struct Unit *target;
    target = select_unit(key);
    (&target->detail)->serial = 0;
    return 0;
}
//! error[ycxx]@6:24
//! error[gcc]@6:22
//! error[clang]@6:24
