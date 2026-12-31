// N3096 6.5.15 and 6.5.16p1–2. The third operand cannot absorb an ungrouped assignment.
#include "api.h"
int bad(struct Channel *p, int n) {
    return n ? 0 : p->status = Ready; //! error:30
}
