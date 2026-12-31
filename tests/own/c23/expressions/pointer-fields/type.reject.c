// N3096 6.2.7 and 6.5.16.1. A different tag cannot initialize the recursive link.
// FLAGS: -pedantic-errors
#include "api.h"
struct Other { int count; };
int bad(struct Other *source)
{
    struct Node node = {nullptr, source};
    return node.count;
}
//! error@7:34
