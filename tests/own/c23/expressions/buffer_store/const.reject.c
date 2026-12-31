// N3096 6.5.2.3p4 and 6.5.16p2. A const receiver prevents replacing the pointer.
#include "api.h"
void bad(const struct Window *p, unsigned char *data) {
    p->cursor = data;
}
//! error[ycxx]@4:8
//! error[gcc]@4:15
//! error[clang]@4:15
