// N3220 6.2.3 and 6.5.3.4. Only Sample has a key.
#include "sample.h"
struct Other { short delta; };
int mismatch(const struct Other *p) {
    return p->key;
}
//! error[ycxx]@5:15
//! error[gcc]@5:13
//! error[clang]@5:15
