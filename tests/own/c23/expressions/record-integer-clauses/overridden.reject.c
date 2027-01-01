// N3096 6.5.16.1 and 6.7.10. Overriding the field cannot excuse an incompatible pointer.
// FLAGS: -pedantic-errors
#include "api.h"
int bad(int *p)
{
    struct Reading sample = {.high = p + 1, .high = 3};
    return observe(&sample);
}
//! error@6:38
