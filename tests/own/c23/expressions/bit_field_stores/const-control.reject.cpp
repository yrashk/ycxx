// [expr.ass]. The bit-field is const through its receiver.
#include "api.h"
void bad(const Sample *p, int n) {
    p->bits = n; //! error
}
