// N3096 6.7.10. A field designation requires an equals sign.
#include "api.h"
void bad(void) {
    static struct Row rows[1] = {
        {.start 23} //! error:17
    };
}
