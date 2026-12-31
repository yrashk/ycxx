// N3096 6.2.1 and 6.7.2.3. The block declaration hides a complete outer structure.
#include "tags.h"
int incomplete(void)
{
    struct Packet;
    struct Packet item;
    return 0;
}
//! error@6:19
