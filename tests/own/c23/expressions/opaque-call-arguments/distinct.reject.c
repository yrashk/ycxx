// N3096 6.2.7 and 6.5.2.2p2. A matching layout does not make the tags compatible.
#include "api.h"
struct Copy { int serial; int mode; };
int bad(struct Request *request)
{
    return identify((struct Copy *)request->payload); //! error:21
}
