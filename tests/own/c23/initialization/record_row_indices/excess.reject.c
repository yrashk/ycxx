// N3096 6.7.10. Positional continuation would exceed the declared bound.
// FLAGS: -pedantic-errors
#include "api.h"
void bad(void) {
    struct Entry rows[2] = {
        [1] = {23},
        {29} //! error:9
    };
}
