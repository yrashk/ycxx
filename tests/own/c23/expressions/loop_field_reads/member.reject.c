// N3096 6.5.2.3p2. The conditional must name a member of Plan.
#include "api.h"
int bad(int key) {
    struct Plan *p;
    p = lookup(key);
    return p->missing ? 1 : 0;
}
//! error[ycxx]@6:15
//! error[gcc]@6:13
//! error[clang]@6:15
