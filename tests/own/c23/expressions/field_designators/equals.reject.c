// N3096 6.7.10. A field designation requires an equals sign.
#include "api.h"
void bad(void) {
    struct Range local = {.step 13}; //! error:33
}
