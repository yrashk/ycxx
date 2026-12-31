// N3096 6.7.10. A positional clause cannot spill into the next row.
// FLAGS: -pedantic-errors
#include "api.h"
void bad(void) {
    static struct Row rows[2] = {
        {.step = 2, 7} //! error:21
    };
}
