// N3220 6.3.2.3, 6.5.3.3 and 6.5.17.2. The child itself is const.
#include "view.h"
int invalid(struct Parent *p) {
    return change(p->payload.edges.first);
}
//! error[ycxx]@4:19
//! error[gcc]@4:35
//! error[clang]@4:19
