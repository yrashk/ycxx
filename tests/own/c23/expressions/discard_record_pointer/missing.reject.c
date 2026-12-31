// N3096 6.5.1 and 6.5.4. Casting to void still requires a declared operand.
#include "api.h"
void bad(Ticket *ticket) {
    (void)missing; //! error:11
}
