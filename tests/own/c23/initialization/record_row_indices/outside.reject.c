// N3096 6.7.10. The computed index equals the fixed bound.
#include "api.h"
void bad(void) {
    static struct Entry rows[3] = {
        [1 + 2] = {13} //! error:10
    };
}
