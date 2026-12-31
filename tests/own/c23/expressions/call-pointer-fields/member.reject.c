// N3096 6.5.2.3p2. The record has no backup member.
#include "api.h"
void bad(struct Transfer *job) {
    transfer(job->backup, job->target);
}
//! error[ycxx]@4:19
//! error[gcc]@4:17
//! error[clang]@4:19
