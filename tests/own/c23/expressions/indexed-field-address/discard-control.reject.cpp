// [conv.qual] and [expr.call]. The function needs a mutable element.
#include "api.h"
int change(unsigned short *);
int bad(const Grid *p) {
    return change(&p->codes[1][2]); //! error
}
