// N3096 6.5.2.2 and 6.7.10. The initializer must supply the argument.
#include "api.h"
int bad(void)
{
    struct Reading sample = {.code = evaluate()};
    return observe(&sample);
}
//! error[ycxx]@5:47
//! error[gcc]@5:38
//! error[clang]@5:47
