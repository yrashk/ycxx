// N3096 6.5.6 and 6.5.16p1–2. The sum cannot be the left operand of assignment.
#include "api.h"
int bad(struct Channel *p) {
    return 1 + p->status = Ready; //! error:26
}
