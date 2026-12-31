// N3096 6.5.16.2p1. An arithmetic destination needs an arithmetic operand.
#include "api.h"
void bad(struct Values *p, int *value) {
    p->small += value; //! error:14
}
