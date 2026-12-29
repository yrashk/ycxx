// N3096 6.5.2.3p4 and 6.5.16p2. The enclosing const reaches the element.
#include "row.h"
int bad(const struct Row *p) {
    p->values[1] = 7; //! error:18
    return 0;
}
