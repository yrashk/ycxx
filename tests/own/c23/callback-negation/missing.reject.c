// N3096 6.5.2.3p2. Negation still requires a declared member.
#include "records.h"
int unavailable(const ReviewTable *table) {
    if (!table->third) return 1;
    return 0;
}
//! error[gcc]@4:15
//! error[clang]@4:17
//! error[ycxx]@4:17
