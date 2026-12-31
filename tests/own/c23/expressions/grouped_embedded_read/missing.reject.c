// N3096 6.5.2.3p2. The inner arrow must select an existing member.
#include "api.h"
int bad(struct Panel *p) {
    return (&p->absent)->value;
}
//! error[ycxx]@4:17
//! error[gcc]@4:15
//! error[clang]@4:17
