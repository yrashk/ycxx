// N3096 6.5.2.2. The indirect call requires one argument.
#include "api.h"
int bad(void) {
    int (*op)(int) = increment;
    return op();
}
//! error[ycxx]@5:15
//! error[gcc]@5:12
//! error[clang]@5:15
