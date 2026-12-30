// N3096 6.5.16.1. A pointer cannot supply the signed short value.
#include "api.h"
int bad(struct Counters *p, int *value) {
    p->delta[1] = value;
    return 0;
}
//! error[ycxx]@4:19
//! error[gcc]@4:17
//! error[clang]@4:17
