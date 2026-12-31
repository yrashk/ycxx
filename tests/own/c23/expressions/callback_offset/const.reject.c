// N3096 6.5.6p9 and 6.5.16.1. Displacement preserves the const element type.
#include "api.h"
int bad(Visit cb, const unsigned char *buffer, unsigned long n, void *ctx) {
    return cb(buffer + n, (int)n, ctx);
}
//! error[ycxx]@4:15
//! error[gcc]@4:22
//! error[clang]@4:15
