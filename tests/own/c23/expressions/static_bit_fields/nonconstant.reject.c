// N3096 6.6 and 6.7.10. A parameter is not a constant initializer for static storage.
#include "api.h"
void bad(int n) {
    static struct Stamp rows[2] = {
        {1, 2, 3, 4},
        {.delta = n} //! error:19
    };
}
