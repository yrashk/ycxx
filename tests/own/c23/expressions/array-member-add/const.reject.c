// N3096 6.5.2.3p4 and 6.5.16p2. The enclosing const reaches the element.
#include "block.h"
int bad(const struct Block *p, int i) {
    p->lane[i] += 3; //! error:16
    return 0;
}
