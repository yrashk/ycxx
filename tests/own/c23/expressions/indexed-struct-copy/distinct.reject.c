// N3220 6.2.7 and 6.5.17.2. Matching layouts do not make distinct tags compatible.
#include "item.h"
struct Other { unsigned char bytes[3]; int value; };
int invalid(struct Item *a, const struct Other *b) {
    a[1] = b[0];
    return 0;
}
//! error[ycxx]@5:12
//! error[gcc]@5:12
//! error[clang]@5:10
