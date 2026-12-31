// N3096 6.5.2.3p4 and 6.5.16p2. A const receiver makes its word read-only.
#include "api.h"
void bad(const struct Values *p) {
    p->word |= 2;
}
//! error[ycxx]@4:8
//! error[gcc]@4:13
//! error[clang]@4:13
