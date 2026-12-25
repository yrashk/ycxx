// N3220 6.5.3.3 and 6.7.7.4. A Transform requires one argument.
#include "api.h"
int bad(Transform fn) {
    return fn();
}
//! error[ycxx]@4:15
//! error[gcc]@4:12
//! error[clang]@4:15
