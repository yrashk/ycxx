// N3096 6.3.2.3 and 6.5.16.1. Conversion to void * cannot discard const.
#include "api.h"
void bad(const struct Console *p) {
    reset(&p->left); //! error:11
}
