// N3096 6.7.2.1p20 and 6.7.10. A flexible member is not an initializer destination.
#include "packet.h"
void bad(void)
{
    struct Packet x = {.data = {3}};
}
//! error[ycxx]@5:25
//! error[gcc]@5:32
//! error[clang]@5:32
