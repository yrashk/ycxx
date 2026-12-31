// N3096 6.5.2.4p1. Postfix increment needs a modifiable element.
#include "api.h"
int bad(const struct Board *p) {
    return p->lane[1]++; //! error:22
}
