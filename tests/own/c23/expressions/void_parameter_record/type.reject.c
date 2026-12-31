// N3096 6.5.16.1 and 6.7.10. The cast result has an incompatible pointee.
#include "api.h"
struct Other { int value; };
void bad(void *ctx) {
    Cell *p = (struct Other *)ctx;
}
//! error[ycxx]@5:16
//! error[gcc]@5:15
//! error[clang]@5:11
