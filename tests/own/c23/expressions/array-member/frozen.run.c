// N3220 6.3.2.1 and 6.5.3.4. Decay preserves the element qualifier.
// PEER: frozen.cpp
// EXIT: 0
#include "buffer.h"

const int *frozen(struct Buffer *p)
{
    return p->frozen;
}
