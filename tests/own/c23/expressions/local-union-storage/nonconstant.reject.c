// N3096 6.6 and 6.7.10. The parameter cannot initialize a static object.
#include "api.h"
int bad(int n)
{
    static Slot state = {.flags = n};
    return inspect_flags(&state);
}
//! error@5:35
