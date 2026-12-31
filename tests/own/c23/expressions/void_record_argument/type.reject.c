// N3096 6.5.2.2p2 and 6.5.3.2. The record address cannot supply an int pointer.
#include "api.h"
void update(int *);
void bad(void) {
    struct Ticket local;
    update(&local); //! error:12
}
