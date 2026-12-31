// N3096 6.5.16.1. The cast result points to const bytes.
// FLAGS: -pedantic-errors
#include "api.h"
int bad(void) {
    struct Buffer r;
    prepare(&r, 13);
    if ((r.data = (const unsigned char *)allocate(r.length)) != 0)
        return 1;
    return 0;
}
//! error[ycxx]@7:19
//! error[gcc]@7:17
//! error[clang]@7:17
