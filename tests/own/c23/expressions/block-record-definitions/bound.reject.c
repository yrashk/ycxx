// N3096 6.2.1 and 6.7.6.2. The positive file enumerator is hidden here.
// FLAGS: -pedantic-errors
#include "outer.h"
int bad(void)
{
    enum { N = -1 };
    struct Row { int slots[N]; };
    return 0;
}
//! error[ycxx]@7:28
//! error[gcc]@7:22
//! error[clang]@7:28
