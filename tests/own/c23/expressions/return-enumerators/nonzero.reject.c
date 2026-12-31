// N3096 6.3.2.3p3 and 6.8.6.4. The nonzero enumerator cannot supply a null pointer.
#include "api.h"
void *bad(void) {
    return Won; //! error:12
}
