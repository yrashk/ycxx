// N3096 6.5.2.2p2 and 6.5.16.1. The argument points to a const object.
#include "api.h"
void bad(void) {
    const struct Ticket local = {};
    stamp(&local); //! error:11
}
