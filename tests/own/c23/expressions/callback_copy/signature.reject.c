// N3096 6.5.16.1 and 6.7.6.3. The source callback requires another argument.
// FLAGS: -pedantic-errors
#include "api.h"
struct Pair { int (*target)(int, int); };
void bad(struct Receiver *dst, const struct Pair *src) {
    dst->target = src->target;
}
//! error[ycxx]@6:24
//! error[gcc]@6:17
//! error[clang]@6:17
