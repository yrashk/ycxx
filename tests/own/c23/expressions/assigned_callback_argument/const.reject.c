// N3096 6.5.16p2. A first assignment still needs a modifiable lvalue.
#include "api.h"
int bad(Transform cb, int input) {
    const int value;
    value = input;
    return 0;
}
//! error[ycxx]@5:5
//! error[gcc]@5:11
//! error[clang]@5:11
