// N3096 6.5.2.3p2. The selected member must belong to Snapshot.
#include "api.h"
int bad(struct Request *request)
{
    return classify(((Snapshot *)request->payload)->sequence);
}
//! error[ycxx]@5:53
//! error[gcc]@5:51
//! error[clang]@5:53
