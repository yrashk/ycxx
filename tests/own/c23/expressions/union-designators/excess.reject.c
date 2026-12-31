// N3096 6.7.10. Switching the active member requires another designator.
// FLAGS: -pedantic-errors
#include "api.h"
int bad(void)
{
    union Pair item = {.other = 53, 59};
    return inspect_other(&item);
}
//! error@6:37
