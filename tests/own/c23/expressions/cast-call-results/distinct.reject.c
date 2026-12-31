// N3096 6.2.7 and 6.5.2.2p2. Equal layouts leave the tags distinct.
#include "api.h"
struct Other { int serial; };
unsigned long bad(struct Envelope *p) {
    return extent((struct Other *)p->context); //! error:19
}
