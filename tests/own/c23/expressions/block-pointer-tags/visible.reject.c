// N3096 6.7.2.3. A pointer declarator cannot hide the visible structure tag.
#include "outer.h"
int bad(void)
{
    union Packet *p = 0;
    return 0;
}
//! error[ycxx]@5:11
//! error[gcc]@5:11
//! error[clang]@5:5
