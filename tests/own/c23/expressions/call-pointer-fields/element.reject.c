// N3096 6.5.2.2 and 6.5.16.1. The field points to unsigned char, incompatible with int.
#include "api.h"
void edit(int *);
void bad(struct Transfer *job) {
    edit(job->target);
}
//! error[ycxx]@5:10
//! error[gcc]@5:13
//! error[clang]@5:10
