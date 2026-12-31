// N3096 6.5.16.1 and 6.7.10. A later switch cannot excuse an invalid conversion.
// FLAGS: -pedantic-errors
#include "records.h"
int bad(int *p)
{
    struct Entry entry = {.alias = p, .value = 101};
    return 0;
}
//! error@6:36
