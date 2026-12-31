// N3096 6.5.2.2p2 and 6.5.16.1. The parameter requires a writable Packet.
#include "api.h"
unsigned int bad(struct Envelope *p) {
    return code((const Packet *)p->context); //! error:17
}
