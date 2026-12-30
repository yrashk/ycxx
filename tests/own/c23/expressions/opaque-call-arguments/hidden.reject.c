// N3096 6.2.1 and 6.5.4. The parameter hides the typedef in the cast.
#include "api.h"
int bad(struct Request *request, int Snapshot)
{
    return identify((Snapshot *)request->payload);
}
//! error[ycxx]@5:32
//! error[gcc]@5:32
//! error[clang]@5:32
