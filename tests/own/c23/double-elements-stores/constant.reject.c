// N3096 6.5.2.3 and 6.5.16. A const receiver makes the selected element nonmodifiable.
#include "packet.h"
void bad(const struct Packet *p)
{
    p->d[0] = 5.;
}
//! error@5:13
