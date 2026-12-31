// N3096 6.5.16.1. A pointer result cannot supply the enum field.
#include "api.h"
int *locate(struct Job *);
void bad(struct Job *p) {
    p->status = locate(p);
}
//! error[ycxx]@5:17
//! error[gcc]@5:17
//! error[clang]@5:15
