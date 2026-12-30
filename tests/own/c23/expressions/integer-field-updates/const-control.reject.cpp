// [expr.post.incr]. A const receiver makes the unsigned member read-only.
#include "api.h"
int bad(const Counters *p) {
    p->type--; //! error
    return 0;
}
