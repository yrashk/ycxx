// N3220 6.3.2.1 and 6.5.3.4. The pointer designates the first element.
// PEER: first.cpp
// EXIT: 0
#include "buffer.h"

int *first(struct Buffer *p)
{
    return p->items;
}
