// N3096 6.5.2.3 and 6.5.16. The nested field of a const receiver is not modifiable.
#include "view.h"
void set(const struct View *p)
{
    p->i = 7;
}
//! error@5:10
