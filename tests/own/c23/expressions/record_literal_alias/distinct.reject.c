// N3096 6.5.2.2 and 6.5.16.1. Equal field lists cannot make the two pointers compatible.
// FLAGS: -pedantic-errors
#include "api.h"
int bad(void) {
    return inspect(&(Threshold){1, 2}, &(Limit){3, 4}); //! error:20
}
