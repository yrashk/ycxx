// [expr.post.incr]. The bit-field is read-only through this pointer.
#include "api.h"
int bad(const Gauge *p) {
    return p->count--; //! error
}
