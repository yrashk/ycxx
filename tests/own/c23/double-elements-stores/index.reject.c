// N3096 6.5.2.1. An array index must have integer type.
#include "packet.h"
void bad(struct Packet *p)
{
    p->d[4.2] = 5.;
}
//! error[gcc]@5:9
//! error[clang]@5:9
//! error[ycxx]@5:10
