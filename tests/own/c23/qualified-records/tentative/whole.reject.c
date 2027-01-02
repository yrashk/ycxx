// N3096 6.5.16. Both operands have the same union tag.
#include "types.h"
const union Sample locked;
Choice source;
void bad(void)
{
    locked = source;
}
//! error@7:12
