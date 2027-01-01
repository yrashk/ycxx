// N3096 6.7.10. A designator must name a member of the structure.
#include "api.h"
int bad(void)
{
    static struct Pair state = {.other = 3};
    return inspect_first(&state);
}
//! error@5:34
