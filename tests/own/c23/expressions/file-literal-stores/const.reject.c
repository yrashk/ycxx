// N3096 6.5.2.3 and 6.5.16. The pointer gives read-only access to the literal.
#include "api.h"
const struct Entry *view = &(struct Entry){3, 7};
int bad(int n)
{
    view->value = n;
    return n;
}
//! error[ycxx]@6:11
//! error[gcc]@6:17
//! error[clang]@6:17
