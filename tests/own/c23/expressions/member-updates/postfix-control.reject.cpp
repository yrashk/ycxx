// [expr.post.incr] and [expr.unary.op]. The postfix result is a prvalue.
#include "machine.h"
int *bad(Machine *m) {
    return &m->runs++; //! error
}
