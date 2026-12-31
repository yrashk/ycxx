// N3096 6.5.6p2. Two pointers cannot be added.
#include "api.h"
int bad(Visit cb, unsigned char *buffer, int *n, void *ctx) {
    return cb(buffer + n, 1, ctx);
}
//! error[ycxx]@4:24
//! error[gcc]@4:22
//! error[clang]@4:22
