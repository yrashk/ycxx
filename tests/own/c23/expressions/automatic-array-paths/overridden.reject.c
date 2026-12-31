// N3096 6.5.16.1 and 6.7.10. The discarded element must still accept its initializer.
// FLAGS: -pedantic-errors
#include "api.h"
int bad(int *p)
{
    struct Row row = {.a[1] = p, .a = {79}};
    return inspect(&row);
}
//! error@6:31
