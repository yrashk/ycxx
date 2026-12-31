// N3096 6.5.2.3 and 6.5.16. Only the source may be read-only here.
#include "api.h"
void bad(const struct Receiver *dst, const struct Source *src) {
    dst->target = src->target;
}
//! error[ycxx]@4:10
//! error[gcc]@4:17
//! error[clang]@4:17
