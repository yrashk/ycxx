// N3096 6.2.7 and 6.5.16.1. The cast produces a pointer to a different structure.
#include "store.h"
typedef struct Other { int value; } Other;
int bad(const struct Provider *provider) {
    Record *pending;
    pending = (Other *)provider->allocate(provider->context, 1, sizeof(Record));
    return 0;
}
//! error[ycxx]@6:16
//! error[gcc]@6:13
//! error[clang]@6:13
