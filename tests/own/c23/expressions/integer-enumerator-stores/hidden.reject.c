// N3220 6.2.1 and 6.5.17.2. The pointer parameter hides the enumerator.
#include "action.h"
int bad(int *Add) {
    int result = 0;
    result = Add;
    return result;
}
//! error[ycxx]@5:14
//! error[gcc]@5:12
//! error[clang]@5:12
