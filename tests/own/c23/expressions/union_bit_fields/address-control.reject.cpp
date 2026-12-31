// [expr.unary.op]. Unary & cannot address a union bit-field.
#include "api.h"
int *bad(Large *p) {
    return &p->bias; //! error
}
