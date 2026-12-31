// N3096 6.5.16.1 and 6.7.10. Initializing a writable field cannot drop pointee const.
// FLAGS: -pedantic-errors
#include "api.h"
int bad(const int *source)
{
    struct Node node = {source};
    return node.count;
}
//! error@6:25
