// N3096 6.7.5. The hidden file enumerator cannot strengthen the local request.
#include "bounds.h"
int weak(void)
{
    enum { N = 2 };
    struct Row { alignas(N) int value; };
    return 0;
}
//! error[ycxx]@6:18
//! error[gcc]@6:33
//! error[clang]@6:18
