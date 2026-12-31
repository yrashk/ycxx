// N3096 6.2.1. The declaration of value has gone out of scope.
#include "api.h"
int bad(void) {
    {
        Delivery value;
        value = Sent;
    }
    return value; //! error:12
}
