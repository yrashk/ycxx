// N3096 6.5.1 and 6.5.15. Both operands must be checked.
#include "api.h"
void bad(void) {
    reserve_bytes(1 ? Width : Missing); //! error:31
}
