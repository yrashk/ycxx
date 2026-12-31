// N3096 6.5.2.3p2. The address points to an integer.
#include "api.h"
int bad(struct Panel *p) {
    return (&p->after)->value;
}
//! error[ycxx]@4:12
//! error[gcc]@4:23
//! error[clang]@4:23
