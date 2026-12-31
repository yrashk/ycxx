// N3096 6.5.16.1 and 6.7.10. Copying a pointer must retain the pointee qualification.
// FLAGS: -pedantic-errors
#include "api.h"
int bad(void)
{
    struct Pair *p = external;
    return p->value;
}
//! error[ycxx]@6:22
//! error[gcc]@6:22
//! error[clang]@6:18
