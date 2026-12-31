// N3096 6.5.16p2. A read-only row does not supply a mutable element.
#include "api.h"
void bad(const struct Table *p) {
    p->grid[0][1] |= 7; //! error:19
}
