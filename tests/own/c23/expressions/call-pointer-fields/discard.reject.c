// N3096 6.5.2.2 and 6.5.16.1. Conversion to void * must retain pointee const.
#include "api.h"
void bad(struct Transfer *job) {
    transfer(job->target, job->source);
}
//! error[ycxx]@4:27
//! error[gcc]@4:30
//! error[clang]@4:27
