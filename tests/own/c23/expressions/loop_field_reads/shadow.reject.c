// N3096 6.2.1 and 6.5.2.3p2. The loop body hides the assigned pointer.
#include "api.h"
int bad(int key) {
    struct Plan *p;
    p = lookup(key);
    do {
        int p = 1;
        if (p->enabled) visit(0);
    } while (0);
    return 0;
}
//! error[ycxx]@8:13
//! error[gcc]@8:14
//! error[clang]@8:16
