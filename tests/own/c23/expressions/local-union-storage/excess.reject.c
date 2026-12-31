// N3096 6.7.10. A second positional initializer cannot select another member.
// FLAGS: -pedantic-errors
#include "api.h"
int bad(void)
{
    static union Slot state = {43, 47};
    return inspect_count(&state);
}
//! error@6:36
