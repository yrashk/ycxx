// N3096 6.2.1 and 6.5.16.1. The pointer parameter hides the enumerator.
#include "api.h"
int bad(int *MORE) {
    Result state = OK;
    state = MORE;
    return 0;
}
//! error[ycxx]@5:13
//! error[gcc]@5:13
//! error[clang]@5:11
