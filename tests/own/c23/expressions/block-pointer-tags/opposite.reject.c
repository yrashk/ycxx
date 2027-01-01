// N3096 6.7.2.3. The outer tag already denotes a union.
#include "outer.h"
int bad(void)
{
    struct Mode *p = 0;
    return 0;
}
//! error[ycxx]@5:12
//! error[gcc]@5:12
//! error[clang]@5:5
