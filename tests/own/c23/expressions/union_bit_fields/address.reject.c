// N3096 6.5.3.2p1. Sharing the union's storage does not give a bit-field an address.
#include "api.h"
int *bad(union Large *p) {
    return &p->bias;
}
//! error[ycxx]@4:16
//! error[gcc]@4:12
//! error[clang]@4:12
