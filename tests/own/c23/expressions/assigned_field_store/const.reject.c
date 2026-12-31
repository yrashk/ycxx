// N3096 6.5.2.3p4 and 6.5.16p2. The assigned pointer designates a const record.
#include "api.h"
int bad(int key) {
    const struct Unit *target;
    target = select_unit(key);
    target->serial = 11;
    return 0;
}
//! error[ycxx]@6:13
//! error[gcc]@6:20
//! error[clang]@6:20
