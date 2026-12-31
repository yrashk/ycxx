// N3096 6.5.2.2. The callback requires one argument.
#include "api.h"
int bad(Check cb) {
    if (!cb || cb()) return 1;
    return 0;
}
//! error[ycxx]@4:19
//! error[gcc]@4:16
//! error[clang]@4:19
