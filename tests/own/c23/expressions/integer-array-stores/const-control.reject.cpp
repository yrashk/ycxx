// [expr.ref] and [expr.ass]. A const receiver makes each byte read-only.
#include "api.h"
int bad(const Header *r, int i, unsigned long bits) {
    r->raw[i] = bits & 31UL; //! error
    return 0;
}
