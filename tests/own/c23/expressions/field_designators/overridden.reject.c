// N3096 6.5.16.1 and 6.7.10. An overridden clause must still type-check.
// FLAGS: -pedantic-errors
#include "api.h"
void build(int *p) {
    struct Range local = {.low = p, .low = 3}; //! error:34
}
