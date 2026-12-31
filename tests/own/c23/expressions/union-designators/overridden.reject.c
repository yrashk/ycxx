// N3096 6.5.16.1 and 6.7.10. An overwritten field must accept its initializer.
// FLAGS: -pedantic-errors
#include "api.h"
int bad(int *p)
{
    union Pair item = {.other = p, .left = 17};
    return inspect_left(&item);
}
//! error@6:33
