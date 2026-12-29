// N3096 6.7 and 6.7.6.2. The second declarator has no bound or initializer.
#include "api.h"
int bad(void) {
    Entry fixed[2], missing[];
    return 0;
}
//! error[ycxx]@4:30
//! error[gcc]@4:21
//! error[clang]@4:21
