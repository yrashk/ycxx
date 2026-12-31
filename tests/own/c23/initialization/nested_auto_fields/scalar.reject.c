// N3096 6.7.10. A second field designator requires a structure or union.
#include "api.h"
void bad(void) {
    struct Packet packet = {
        .prefix.base = 7
    };
}
//! error[gcc]@5:9
//! error[clang]@5:16
//! error[ycxx]@5:17
