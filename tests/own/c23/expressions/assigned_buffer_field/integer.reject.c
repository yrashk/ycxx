// N3096 6.5.9. A nonzero integer is not a null pointer constant.
// FLAGS: -pedantic-errors
#include "api.h"
int bad(void) {
    struct Buffer r;
    prepare(&r, 18);
    if ((r.data = (unsigned char *)allocate(r.length)) != 1)
        return 1;
    return 0;
}
//! error[ycxx]@7:59
//! error[gcc]@7:56
//! error[clang]@7:56
