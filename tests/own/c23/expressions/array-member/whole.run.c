// N3220 6.3.2.1 and 6.5.4.2. Unary address preserves the entire array type.
// PEER: whole.cpp
// EXIT: 0
#include "buffer.h"

int whole(struct Buffer *p)
{
    int (*a)[3] = &p->items;
    return a != 0;
}
