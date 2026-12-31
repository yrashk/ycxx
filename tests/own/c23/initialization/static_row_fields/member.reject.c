// N3096 6.2.3 and 6.7.10. The designator must name a member of the element type.
#include "api.h"
void bad(void) {
    static struct Row rows[1] = {
        {.stride = 13} //! error:11
    };
}
