// N3096 6.7.2.1p3. A flexible record cannot be an array element.
// FLAGS: -pedantic-errors
#include "packet.h"
void bad(void)
{
    struct Packet batch[2] = {};
}
//! error[ycxx]@6:19
//! error[gcc]@6:19
//! error[clang]@6:24
