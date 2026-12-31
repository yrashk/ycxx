// N3096 6.5.2.2 and 6.5.16.1. The call cannot discard the literal's const qualifier.
// FLAGS: -pedantic-errors
#include "api.h"
int bad(void) {
    return check_local(&(const struct Frame){3, 5, 7, 11});
}
//! error[ycxx]@5:26
//! error[gcc]@5:24
//! error[clang]@5:24
