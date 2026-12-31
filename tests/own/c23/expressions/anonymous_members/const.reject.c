// N3096 6.5.2.3 and 6.5.16. Qualifying the host also qualifies the promoted field.
#include "sample.h"
void bad(const struct Sample *p) {
    p->level = 3;
}
//! error[ycxx]@4:8
//! error[gcc]@4:14
//! error[clang]@4:14
