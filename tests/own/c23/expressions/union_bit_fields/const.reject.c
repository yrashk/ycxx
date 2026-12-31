// N3096 6.5.16p2. A const union's field cannot be modified.
#include "api.h"
void bad(const union Compact *p) {
    p->code = 1;
}
//! error[ycxx]@4:8
//! error[gcc]@4:13
//! error[clang]@4:13
