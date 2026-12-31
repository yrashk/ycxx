// N3096 6.7.10. Unnamed padding does not provide a fifth initializer slot.
// FLAGS: -pedantic-errors
#include "api.h"
void bad(void) {
    struct Reading r = {1, 2, 3, 4, 5}; //! error:37
}
