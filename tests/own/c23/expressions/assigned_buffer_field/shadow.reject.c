// N3096 6.2.1 and 6.5.2.2. The parameter hides the allocator.
#include "api.h"
int bad(int allocate) {
    struct Buffer r;
    prepare(&r, 15);
    if ((void *)0 == (r.data = (unsigned char *)allocate(r.length)))
        return 1;
    return 0;
}
//! error[ycxx]@6:49
//! error[gcc]@6:49
//! error[clang]@6:57
