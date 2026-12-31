// N3096 6.2.1. The pointer's declaration ends before the condition.
#include "api.h"
int bad(struct Device *p) {
    {
        Control *local;
        local = (Control *)p->state;
    }
    if (local->enabled) notify(1); //! error:9
    return 0;
}
