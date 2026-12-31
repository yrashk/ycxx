// N3096 6.5.16p2. The receiver prevents replacing the callback.
#include "api.h"
Result bad(const struct Filter *filter, Hook callback) {
    filter->action = callback;
    return Refused;
}
//! error[ycxx]@4:13
//! error[gcc]@4:20
//! error[clang]@4:20
