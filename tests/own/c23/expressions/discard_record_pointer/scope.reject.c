// N3096 6.2.1. The parameter belongs to the preceding definition.
#include "api.h"
void first(Ticket *ticket) {
    (void)ticket;
}
void second(void) {
    (void)ticket; //! error:11
}
