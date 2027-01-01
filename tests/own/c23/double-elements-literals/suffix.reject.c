// N3096 6.4.4.2. An unsigned integer suffix cannot follow a fractional constant.
#include "api.h"
void bad(struct Samples *p)
{
    p->d[0] = 4.2u;
}
//! error[gcc]@5:15
//! error[clang]@5:18
//! error[ycxx]@5:18
