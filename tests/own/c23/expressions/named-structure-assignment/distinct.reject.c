// N3096 6.2.7 and 6.5.16.1. The two tags identify distinct types with the same members.
#include "api.h"
struct Other { int before; int values[3]; int after; };
int bad(void) {
    struct Row dst = {};
    struct Other src = {};
    dst = src;
    return 0;
}
//! error[ycxx]@7:11
//! error[gcc]@7:11
//! error[clang]@7:9
