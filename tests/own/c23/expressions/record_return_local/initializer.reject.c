// N3096 6.2.7 and 6.7.10. A matching destination and result do not repair the initializer.
#include "api.h"
struct Other { int x; int y; };
struct Other bad(int n) {
    struct Other value = make_pair(n);
    return value;
}
//! error[ycxx]@5:26
//! error[gcc]@5:26
//! error[clang]@5:18
