// N3096 6.5.6p2. A function pointer does not point to a complete object type.
// FLAGS: -pedantic-errors
#include "api.h"
int bad(struct Route *p) {
    return p->handler + 1 ? 1 : 0; //! error:23
}
