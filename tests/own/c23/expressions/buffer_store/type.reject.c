// N3096 6.5.6 and 6.5.16.1. Displacement preserves the pointed-to type.
#include "api.h"
void bad(struct Window *p, int *words) {
    p->end = words + 1;
}
//! error[ycxx]@4:14
//! error[gcc]@4:12
//! error[clang]@4:12
