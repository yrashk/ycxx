// N3096 6.5.16.1 and 6.7.6.3. Function pointers must have compatible signatures.
// FLAGS: -pedantic-errors
#include "api.h"
typedef int (*Binary)(int, int);
void bad(Binary other) {
    Action current = adjust;
    current = other;
}
//! error[ycxx]@7:15
//! error[gcc]@7:13
//! error[clang]@7:13
