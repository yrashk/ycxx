// N3096 6.5.16.1 and 6.7.10. A later child initializer cannot erase a constraint violation.
// FLAGS: -pedantic-errors
#include "api.h"
void bad(int *p) {
    struct Packet packet = {
        .part.base = p, //! error:22
        .part = {9}
    };
}
