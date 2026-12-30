// N3096 6.5.3.2, 6.5.16.1 and 6.7.10. Address formation preserves const.
// FLAGS: -pedantic-errors
#include "api.h"
int read(void) {
    const struct Pair source = {3, 5};
    struct Pair *p = &source; //! error
    return p->left;
}
