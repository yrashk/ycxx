// N3096 6.5.2.3p4 and 6.5.16p2. Grouping preserves pointee const.
#include "api.h"
void bad(const Gauge *p) {
    (p)->reading = 0;
}
//! error[ycxx]@4:10
//! error[gcc]@4:18
//! error[clang]@4:18
