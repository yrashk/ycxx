// N3096 6.3.2.3p3 and 6.7.10p12. The enumerator has a nonzero value.
#include "api.h"
void bad(void) {
    unsigned char *selected = Limit;
}
//! error[ycxx]@4:31
//! error[gcc]@4:31
//! error[clang]@4:20
