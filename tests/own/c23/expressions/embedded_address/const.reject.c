// N3096 6.5.2.3p4 and 6.5.16.1. The subobject inherits const.
#include "api.h"
void bad(const struct Console *p) {
    turn(&p->right, 7); //! error:10
}
