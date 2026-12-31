// N3096 6.2.1 and 6.5.2.3p2. The inner integer hides the pointer.
#include "api.h"
int bad(struct Device *p) {
    Control *local;
    local = (Control *)p->state;
    {
        int local = 1;
        if (local->enabled) notify(1);
    }
    return 0;
}
//! error[ycxx]@8:13
//! error[gcc]@8:18
//! error[clang]@8:20
