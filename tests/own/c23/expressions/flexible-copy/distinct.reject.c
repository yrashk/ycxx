// N3096 6.2.7 and 6.5.16.1. Identical fields do not give distinct tags compatible types.
#include "packet.h"
struct Other { int id; unsigned char tag; unsigned char data[]; };
int wrong(struct Packet *dst, struct Other *src)
{
    *dst = *src;
    return 0;
}
//! error[ycxx]@6:12
//! error[gcc]@6:12
//! error[clang]@6:10
