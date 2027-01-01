// N3096 6.7.10. The selected union is followed only by the outer tail.
// FLAGS: -pedantic-errors
#include "records.h"
int bad(void)
{
    struct Entry entry = {.alias = 79, 83, 89};
    return 0;
}
//! error@6:44
