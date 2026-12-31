// N3096 6.5.2.3p2. The id belongs to the enclosing device.
#include "api.h"
int bad(struct Device *p) {
    Control *local;
    local = (Control *)p->state;
    if (local->id) notify(1);
    return 0;
}
//! error[ycxx]@6:16
//! error[gcc]@6:14
//! error[clang]@6:16
