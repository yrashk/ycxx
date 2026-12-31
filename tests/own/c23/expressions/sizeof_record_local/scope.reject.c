// N3096 6.2.1 and 6.5.3.4. The name has gone out of scope.
#include "api.h"
unsigned long bad(void) {
    {
        Packet item;
    }
    return sizeof item; //! error:19
}
