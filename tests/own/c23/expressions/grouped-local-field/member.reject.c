// N3096 6.5.2.3p2. The pointed-to structure must contain the named member.
#include "api.h"
void bad(void) {
    Badge badge;
    (&badge)->missing = 7;
}
//! error[ycxx]@5:15
//! error[gcc]@5:13
//! error[clang]@5:15
