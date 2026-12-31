// N3096 6.5.6p2. Pointer addition requires a complete pointed-to object type.
// FLAGS: -pedantic-errors
#include "api.h"
void *bad(struct Buffer *p, unsigned long n) {
    return p->data + n;
}
//! error[ycxx]@5:12
//! error[gcc]@5:20
//! error[clang]@5:20
