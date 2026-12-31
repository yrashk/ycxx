// N3096 6.5.2.1p1. Neither subscript operand has pointer type.
#include "api.h"
int bad(struct View *p) {
    return p->tag[1]; //! error:18
}
