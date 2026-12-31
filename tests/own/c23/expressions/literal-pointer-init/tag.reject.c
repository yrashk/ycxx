// N3096 6.2.7 and 6.7.10. Distinct tags prevent pointer compatibility.
// FLAGS: -pedantic-errors
#include "api.h"
struct Other { int x; int y; };
int bad(void)
{
    struct Pair *p = &(struct Other){3, 5};
    return 0;
}
//! error[ycxx]@7:22
//! error[gcc]@7:22
//! error[clang]@7:18
