// N3096 6.5.2.2p2. A pointer cannot supply an int argument.
#include "api.h"
int bad(Test cb, int *p) {
    return (*cb)(p); //! error:18
}
