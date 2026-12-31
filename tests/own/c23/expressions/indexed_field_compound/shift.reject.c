// N3096 6.5.7 and 6.5.16.2. A pointer cannot supply a shift count.
#include "api.h"
void bad(struct Table *p, int *n) {
    p->lane[1] >>= n;
}
//! error[ycxx]@4:20
//! error[gcc]@4:16
//! error[clang]@4:16
