// N3096 6.5.2.3 and 6.5.16. The member inherits const from its object.
#include "api.h"
void replace(void) {
    const struct Pair target = {};
    target.left = 42; //! error
}
