// N3096 6.2.7 and 6.5.16.1. Matching layout cannot reconcile distinct tags.
// FLAGS: -pedantic-errors
#include "api.h"
struct Other { unsigned char kind; int value; unsigned char tail; };
Reading *bad = &(struct Other){7, 11, 13};
//! error[ycxx]@5:16
//! error[gcc]@5:16
//! error[clang]@5:10
