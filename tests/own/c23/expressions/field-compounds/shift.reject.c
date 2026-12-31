// N3096 6.5.7p2 and 6.5.16.2. The shift count must have integer type.
#include "api.h"
void bad(struct Values *p, int *count) {
    p->wide >>= count; //! error:13
}
