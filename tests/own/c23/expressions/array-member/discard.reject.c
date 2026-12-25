// N3220 6.3.2.1 and 6.5.17.2. The array elements are const.
#include "buffer.h"
int *bad(struct Buffer *p)
{
    return p->frozen; //! error:12
}
