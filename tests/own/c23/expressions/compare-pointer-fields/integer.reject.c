// N3096 6.5.8p2. An integer cannot supply the other pointer operand.
// FLAGS: -pedantic-errors
#include "api.h"
int bad(struct Range *p) {
    return p->cursor >= p->guard; //! error:22
}
