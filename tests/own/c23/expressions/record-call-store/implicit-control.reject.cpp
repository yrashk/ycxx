// [expr.ass] and [conv.ptr]. C++ requires an explicit conversion from void * here.
#include "store.h"
int bad(const Provider *provider) {
    Record *pending;
    pending = provider->allocate(provider->context, 1, sizeof(Record)); //! error
    return 0;
}
