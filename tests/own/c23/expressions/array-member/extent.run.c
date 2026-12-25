// N3220 6.3.2.1 and 6.5.4.4. The array retains its bound without evaluating the receiver.
// PEER: extent.cpp
// EXIT: 0
#include "buffer.h"

unsigned long extent(struct Buffer *p)
{
    return sizeof(p->items);
}
