// N3096 6.3.2.1 and 6.5.16. The destination must be modifiable.
#include "api.h"
int bad(void) {
    const Result state = OK;
    state = MORE;
    return 0;
}
//! error[ycxx]@5:5
//! error[gcc]@5:11
//! error[clang]@5:11
