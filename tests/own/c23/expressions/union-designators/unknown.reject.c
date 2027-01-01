// N3096 6.7.10. A valid final selection cannot hide an unknown earlier designator.
#include "api.h"
int bad(void)
{
    union Pair item = {.absent = 43, .other = 47};
    return inspect_other(&item);
}
//! error@5:25
