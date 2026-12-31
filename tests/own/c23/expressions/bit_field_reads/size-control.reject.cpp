// [expr.sizeof]. A full-width bit-field still has no sizeof.
#include "api.h"
unsigned long bad(const Meter *p) {
    return sizeof(p->whole); //! error
}
