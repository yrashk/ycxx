// N3096 6.3.2.3p3 and 6.5.16.1. A runtime integer cannot supply a null pointer constant.
#include "api.h"
void bad(struct Slots *p, int code) {
    p->source = code;
}
//! error[ycxx]@4:17
//! error[gcc]@4:15
//! error[clang]@4:15
