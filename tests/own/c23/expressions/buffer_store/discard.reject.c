// N3096 6.5.16.1. The destination requires a writable byte.
#include "api.h"
void bad(struct Window *p, const unsigned char *data) {
    p->cursor = data;
}
//! error[ycxx]@4:17
//! error[gcc]@4:15
//! error[clang]@4:15
