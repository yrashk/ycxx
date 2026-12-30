// N3096 6.5.16.1. Conversion from void pointer cannot discard const.
#include "store.h"
const void *lookup(void *, unsigned long, unsigned long);
int bad(const struct Provider *provider) {
    Record *pending;
    pending = lookup(provider->context, 1, sizeof(Record));
    return 0;
}
//! error[ycxx]@6:15
//! error[gcc]@6:13
//! error[clang]@6:13
