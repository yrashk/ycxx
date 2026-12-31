// N3096 6.5.2.3. The complete structure has no such member.
#include "api.h"
int bad(int n)
{
    external->missing = n;
    return n;
}
//! error[ycxx]@5:15
//! error[gcc]@5:13
//! error[clang]@5:15
