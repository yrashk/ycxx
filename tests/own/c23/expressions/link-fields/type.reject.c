// N3096 6.5.16.1 and 6.7.10. The replaced pointer still needs a compatible referent.
// FLAGS: -pedantic-errors
#include "api.h"
struct Other { int tag; };
int bad(struct Other *source)
{
    struct Link link = {.next = source, .next = 0};
    return link.tag;
}
//! error@7:33
