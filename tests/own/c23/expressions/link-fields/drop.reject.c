// N3096 6.5.16.1 and 6.7.10. Overriding a clause cannot repair a lost qualifier.
// FLAGS: -pedantic-errors
#include "api.h"
int bad(const struct Link *source)
{
    struct Link link = {.next = source, .next = nullptr};
    return link.tag;
}
//! error@6:33
