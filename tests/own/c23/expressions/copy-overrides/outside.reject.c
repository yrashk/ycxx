// N3096 6.7.10. A prior copy does not extend the array bound.
#include "pair.h"
int bad(void)
{
    struct P source = {11, 13};
    struct P rows[2] = {source, [2].y = 29};
    return rows[0].x;
}
//! error@6:34
