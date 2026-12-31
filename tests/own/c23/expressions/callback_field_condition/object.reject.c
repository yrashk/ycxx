// N3096 6.5.15p3. An object pointer and a function pointer are incompatible arms.
// FLAGS: -pedantic-errors
#include "api.h"
void bad(struct Route *p, int *object) {
    (void)(p->tag ? p->handler : object);
}
//! error[ycxx]@5:19
//! error[gcc]@5:32
//! error[clang]@5:19
