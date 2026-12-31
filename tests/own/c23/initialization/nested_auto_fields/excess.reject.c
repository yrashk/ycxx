// N3096 6.7.10. Explicit braces stop continuation at the end of the child.
// FLAGS: -pedantic-errors
#include "api.h"
void bad(void) {
    struct Packet packet = {
        .part = {.count = 3, 5} //! error:30
    };
}
