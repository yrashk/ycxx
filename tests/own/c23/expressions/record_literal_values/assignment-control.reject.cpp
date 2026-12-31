// [class.copy.assign]. The implicitly declared assignment operators cannot accept Other.
#include "api.h"
struct Other { int base; int delta; };
void bad() {
    Change local{3, 7};
    local = Other{5, 8};
}
//! error[ycxx]@6:5
//! error[gcc]@6:23
//! error[clang]@6:11
