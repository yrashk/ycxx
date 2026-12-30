// N3096 6.5.2.2, 6.5.2.3 and 6.5.16.1. Const reaches the selected matrix element.
#include "api.h"
int change(unsigned short *);
int bad(const struct Grid *p) {
    return change(&p->codes[1][2]); //! error:19
}
