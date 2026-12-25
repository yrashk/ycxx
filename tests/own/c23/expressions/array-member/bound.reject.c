// N3220 6.5.4.2 and 6.7.7.3. The pointer retains the declared bound of three.
#include "buffer.h"
int bad(struct Buffer *p)
{
    int (*a)[2] = &p->items;
    return a != 0;
}
//! error[ycxx]@5:19
//! error[gcc]@5:19
//! error[clang]@5:11
