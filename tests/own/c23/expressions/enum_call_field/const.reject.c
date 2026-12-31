// N3096 6.5.16p2. The compatible call result cannot be stored through a const receiver.
#include "api.h"
void bad(const struct Job *p, struct Job *source) {
    p->status = compute(source);
}
//! error[ycxx]@4:8
//! error[gcc]@4:15
//! error[clang]@4:15
