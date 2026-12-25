// N3220 6.5.3.3 and 6.7.7.4. A Transform has no second parameter.
#include "api.h"
int bad(Transform fn) {
    return fn(1, 2);
}
//! error[ycxx]@4:18
//! error[gcc]@4:12
//! error[clang]@4:18
