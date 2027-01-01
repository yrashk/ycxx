// N3096 6.7.2.1p20 and 6.7.10. The second integer is the final fixed field.
// FLAGS: -pedantic-errors
#include "packet.h"
void bad(void)
{
    struct Packet x = {1, 2, 3};
}
//! error@6:30
