// N3096 6.5.16.1. Matching layout does not make distinct tags compatible.
#include "records.h"
struct Other { int id; int cost; };
int bad(int count) {
    Ticket a[2], b[3];
    struct Other *p;
    p = choose(count, a, b);
    return 0;
}
//! error[ycxx]@7:9
//! error[gcc]@7:7
//! error[clang]@7:7
