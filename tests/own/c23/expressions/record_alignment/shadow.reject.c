// N3096 6.2.1 and 6.5.3. The parameter hides the typedef.
// FLAGS: -pedantic-errors
#include "api.h"
unsigned long bad(int Band) {
    return alignof(Band);
}
//! error[ycxx]@5:20
//! error[gcc]@5:12
//! error[clang]@5:12
