// N3096 6.3.2.1 and 6.5.16. Initialization is valid, assignment is not.
#include "api.h"
void replace(void) {
    const struct Pair target = {};
    struct Pair other = {3, 5};
    target = other; //! error
}
