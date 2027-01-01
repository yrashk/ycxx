// N3096 6.5.16.1 and 6.7.10. Conditional execution cannot relax pointer compatibility.
// FLAGS: -pedantic-errors
#include "api.h"
struct Other { int x; int y; };
int bad(int n)
{
    if (n) {
        struct Pair *p = &(struct Other){n, 3};
        return p->x;
    }
    return 0;
}
//! error[ycxx]@8:26
//! error[gcc]@8:26
//! error[clang]@8:22
