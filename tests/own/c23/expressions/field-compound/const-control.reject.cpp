// [expr.assign]. A non-mutable field of a const object is read-only.
#include "machine.h"
int bad(const Machine *m) {
    m->total += 1; //! error
    return 0;
}
