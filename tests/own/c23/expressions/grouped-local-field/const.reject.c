// N3096 6.5.2.3p4 and 6.5.16p2. Grouping cannot remove const.
#include "api.h"
void bad(void) {
    const Badge badge = {};
    (&badge)->serial = 7;
}
//! error[ycxx]@5:15
//! error[gcc]@5:22
//! error[clang]@5:22
