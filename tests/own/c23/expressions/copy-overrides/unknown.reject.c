// N3096 6.7.10. The member designator is resolved in the copied pair.
#include "pair.h"
int bad(void)
{
    struct P source = {11, 13};
    struct Container item = {source, 17, 19, .first.second = 29};
    return item.first.x;
}
//! error@6:53
