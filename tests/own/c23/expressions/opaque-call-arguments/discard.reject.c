// N3096 6.5.2.2p2 and 6.5.16.1. The parameter requires a writable Snapshot.
#include "api.h"
int bad(struct Request *request)
{
    return identify((const Snapshot *)request->payload); //! error:21
}
