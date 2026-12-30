// N3096 6.2.1 and 6.5.4. The parameter hides the typedef in the cast.
#include "store.h"
int bad(const struct Provider *provider, int Entry) {
    Record *pending;
    pending = (Entry *)provider->allocate(provider->context, 1, sizeof(Record));
    return 0;
}
//! error[ycxx]@5:16
//! error[gcc]@5:23
//! error[clang]@5:23
