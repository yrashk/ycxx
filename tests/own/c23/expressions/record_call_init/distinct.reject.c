// N3096 6.2.7 and 6.7.10. Identical member lists do not make these tags compatible.
#include "api.h"
struct Other { int first; int second; };
int bad(int n) {
    struct Other value = make_pair(n);
    return value.first;
}
//! error[ycxx]@5:26
//! error[gcc]@5:26
//! error[clang]@5:18
