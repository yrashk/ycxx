// N3220 6.5.17.2. The pointer cannot supply a short value.
#include "sample.h"
int invalid(struct Sample *p, int value) {
    p->delta = &value;
    return 0;
}
//! error[ycxx]@4:16
//! error[gcc]@4:14
//! error[clang]@4:14
