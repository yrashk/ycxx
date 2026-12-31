// N3096 6.2.1 and 6.7.2.3. Repeating a forward declaration does not complete the union.
#include "tags.h"
int incomplete(void)
{
    union Flag;
    union Flag;
    union Flag item;
    return 0;
}
//! error@7:16
