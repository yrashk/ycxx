// N3096 6.5.16p2. The destination member must be writable.
#include "api.h"
void bad(const struct Report *p, int code) {
    p->status = classify(code);
}
//! error[ycxx]@4:8
//! error[gcc]@4:15
//! error[clang]@4:15
