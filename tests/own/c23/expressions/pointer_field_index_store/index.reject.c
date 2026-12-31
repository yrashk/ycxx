// N3096 6.5.2.1p1. The index cannot be another pointer.
#include "api.h"
void bad(struct Output *p, int *i) {
    p->words[i] = 9; //! error:13
}
