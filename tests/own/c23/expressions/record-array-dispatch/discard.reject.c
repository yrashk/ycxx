// N3096 6.5.16.1. The result points to a const object.
#include "records.h"
const Badge *lookup(unsigned int, Badge *, Badge *);
int bad(int count) {
    Badge a[3], b[2];
    Badge *p;
    p = lookup(count, a, b);
    return 0;
}
//! error[ycxx]@7:9
//! error[gcc]@7:7
//! error[clang]@7:7
